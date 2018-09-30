/*****************************************************************************
 *
 *  $Id$
 *
 *  Copyright 2017 Richard Hacker (lerichi at gmx dot net)
 *
 *  This file is part of the pdserv library.
 *
 *  The pdserv library is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU Lesser General Public License as published
 *  by the Free Software Foundation, either version 3 of the License, or (at
 *  your option) any later version.
 *
 *  The pdserv library is distributed in the hope that it will be useful, but
 *  WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY
 *  or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU Lesser General Public
 *  License for more details.
 *
 *  You should have received a copy of the GNU Lesser General Public License
 *  along with the pdserv library. If not, see <http://www.gnu.org/licenses/>.
 *
 *****************************************************************************/

#include "TCP.h"
#include "Debug.h"

#include <cerrno>
#include <cstring>      // memset()
#include <stdexcept>
#include <sstream>
#include <unistd.h>     // close()
#include <sys/select.h> // select()
#include <sys/time.h>   // struct timeval

// socket stuff: getaddrinfo(), gai_strerror(), connect(), bind(),
// setsockopt(), inet_ntop()
#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netdb.h>

using namespace net;

#define MAX(a,b) ((a) > (b) ? (a) : (b))

/////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////////
void parseIpAddr(const struct sockaddr *sa, std::string *ip, uint16_t *port)
{
    // Select sinX_addr field and set port number depending on address family
    char ipstr[MAX(INET6_ADDRSTRLEN, INET_ADDRSTRLEN) + 1];
    void *addr = 0;
    switch (sa->sa_family) {
        case AF_INET:
            {
                struct sockaddr_in *s = (struct sockaddr_in*)sa;
                addr = &s->sin_addr;
                *port = ntohs(s->sin_port);
            }
            break;
        case AF_INET6:
            {
                struct sockaddr_in6 *s = (struct sockaddr_in6*)sa;
                addr = &s->sin6_addr;
                *port = ntohs(s->sin6_port);
            }
            break;
    }

    if (addr and ::inet_ntop(sa->sa_family, addr, ipstr, sizeof ipstr))
        *ip = ipstr;
}

/////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////////
TCPSocket::TCPSocket(): fd(-1)
{
}

/////////////////////////////////////////////////////////////////////////////
TCPSocket::~TCPSocket()
{
    close();
}

/////////////////////////////////////////////////////////////////////////////
bool TCPSocket::listenTo(
        const std::string& interface, const std::string& port, int backlog)
{
    struct addrinfo hints;
    ::memset(&hints, 0, sizeof(struct addrinfo));
    hints.ai_family = interface.empty() ? AF_INET : AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM; /* TCP socket */
    hints.ai_protocol = 0;           /* Any protocol */
    hints.ai_flags = AI_PASSIVE;

    struct addrinfo *result;
    int s = ::getaddrinfo(interface.empty() ? NULL : interface.c_str(),
            port.c_str(), &hints, &result);
    if (s != 0) {
        std::ostringstream os;
        os << "getaddrinfo("
            << "address=" << interface << ", "
            << "port=" << port << "): "
            << ::gai_strerror(s);
        throw os.str();
    }

    close();

    /* getaddrinfo() returns a list of address structures.
       Try each address until we successfully connect(2).
       If socket(2) (or connect(2)) fails, we (close the socket
       and) try the next address. */

    const char* errfunc = 0;
    for (struct addrinfo* rp = result;
            rp and !errfunc and fd < 0; rp = rp->ai_next) {

        fd = ::socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (fd < 0)
            continue;

        // Reuse port
        int optval = 1;
        if (::setsockopt(fd,
                    SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval))) {
            errfunc = "setsockopt";
        }
        else if (!::bind(fd, rp->ai_addr, rp->ai_addrlen)) {
            if (!::listen(fd, backlog)) {
                addr = *rp->ai_addr;
            }
            else {
                errfunc = "listen";
            }
        }
        else
            close();
    }

    ::freeaddrinfo(result);

    if (errfunc)
        throw std::string(errfunc).append("(): ").append(::strerror(errno));

    return fd >= 0;
}

/////////////////////////////////////////////////////////////////////////////
void TCPSocket::close()
{
    if (fd >= 0)
        ::close(fd);
    fd = -1;
}

/////////////////////////////////////////////////////////////////////////////
TCPSocket::operator bool() const
{
    return fd >= 0;
}

/////////////////////////////////////////////////////////////////////////////
bool TCPSocket::isPendingConnection()
{
    if (fd < 0)
        return false;

    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(fd, &readfds);
    return ::select(fd + 1, &readfds, 0, 0, 0) > 0;
}

/////////////////////////////////////////////////////////////////////////////
int TCPSocket::accept(struct sockaddr *peer, socklen_t *len)
{
    int rv = ::accept(fd, peer, len);
    return rv >= 0 ? rv : -errno;
}

/////////////////////////////////////////////////////////////////////////////
void TCPSocket::reject()
{
    ::close(accept(0, 0));
}

/////////////////////////////////////////////////////////////////////////////
std::string TCPSocket::getAddr(char sep) const
{
    std::string host;
    uint16_t port;
    parseIpAddr(&addr, &host, &port);

    std::ostringstream os;
    os << port;
    return host + sep + os.str();
}

/////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////////
TCPSession::TCPSession(TCPSocket *socket)
{
    struct sockaddr_storage sa;
    socklen_t len;

    len = sizeof sa;
    fd = socket->accept((struct sockaddr*)&sa, &len);
    if (fd < 0)
        throw static_cast<int>(errno);

//    len = sizeof sa;
//    if (::getpeername(fd, (struct sockaddr*)&sa, &len))
//        return;

    peerIp = "Unknown";
    peerPort = 0;
    parseIpAddr((struct sockaddr*)&sa, &peerIp, &peerPort);
    log_debug("PeerAddr=%s", getPeerAddr().c_str());

    // Set server FQDN
    peerName = "Unknown";
    char host[NI_MAXHOST];
    if (!::getnameinfo((struct sockaddr*)&sa, len,
                host, NI_MAXHOST, 0, 0, NI_NUMERICSERV))
        peerName = host;
}

/////////////////////////////////////////////////////////////////////////////
TCPSession::~TCPSession()
{
    ::close(fd);
}

/////////////////////////////////////////////////////////////////////////////
std::string TCPSession::getPeerAddr(char sep) const
{
    std::ostringstream os;
    os << peerPort;
    return peerIp + sep + os.str();
}

/////////////////////////////////////////////////////////////////////////////
std::string TCPSession::getPeerName() const
{
    return peerName;
}

/////////////////////////////////////////////////////////////////////////////
bool TCPSession::isPendingRead(int msec) const
{
    struct timeval timeval;
    timeval.tv_sec = msec / 1000;
    timeval.tv_usec = (msec - timeval.tv_sec*1000) * 1000;

    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(fd, &readfds);
    return ::select(fd + 1, &readfds, 0, 0, &timeval) > 0;
}

/////////////////////////////////////////////////////////////////////////////
ssize_t TCPSession::readData(void *buf, size_t len)
{
    int rv = ::read(fd, buf, len);
    return rv >= 0 ? rv : -errno;;
}

/////////////////////////////////////////////////////////////////////////////
ssize_t TCPSession::writeData(const void *buf, size_t len)
{
    int rv = ::write(fd, buf, len);
    return rv >= 0 ? rv : -errno;;
}
