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


/////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////////
void parseIpAddr(const struct sockaddr *sa,
        std::string *ip, uint16_t *port)
{
    // Select sinX_addr field and set port number depending on address family
    char ipstr[INET6_ADDRSTRLEN + 1];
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
TCPSocket::TCPSocket(const std::string &bindaddr):
    sfd(-1), backlog(5)
{
    size_t colon = bindaddr.rfind(':');

    // Separate out port
    if (colon == std::string::npos)
        throw std::string("Colon not present in address");
    if (colon + 1 == bindaddr.size())
        throw std::string("No port after colon");

    // Find interface part
    std::string addr(bindaddr.substr(0, colon));
    const char *port =  bindaddr.c_str() + colon + 1;

    /* Obtain address(es) matching host/port */

    struct addrinfo hints;
    ::memset(&hints, 0, sizeof(struct addrinfo));
    hints.ai_family = AF_UNSPEC;    /* Allow IPv4 or IPv6 */
    hints.ai_socktype = SOCK_STREAM; /* TCP socket */
    hints.ai_flags = 0;
    hints.ai_protocol = 0;          /* Any protocol */

    struct addrinfo *result, *rp;
    int s = ::getaddrinfo(addr.c_str(), port, &hints, &result);
    if (s != 0)
        throw std::string("getaddrinfo(): ")
            .append(::gai_strerror(s));

    /* getaddrinfo() returns a list of address structures.
       Try each address until we successfully connect(2).
       If socket(2) (or connect(2)) fails, we (close the socket
       and) try the next address. */

    const char* errfunc = 0;
    for (rp = result; rp != NULL; rp = rp->ai_next) {
        sfd = ::socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (sfd == -1)
            continue;

        // Reuse port
        int optval = 1;
        if (::setsockopt(sfd,
                    SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval))) {
            errfunc = "setsockopt";
            goto out;
        }

        if (!::bind(sfd, rp->ai_addr, rp->ai_addrlen)) {
            parseIpAddr(rp->ai_addr, &localIp, &localPort);
            log_debug("LocalAddr=%s", getAddr().c_str());
            break;                  /* Success */
        }

        ::close(sfd);
        sfd = -1;
    }

    if (sfd >= 0 and ::listen(sfd, backlog)) {
        errfunc = "listen";
        goto out;
    }

    ::freeaddrinfo(result);

    return;

out:
    int errno_ = errno;
    ::freeaddrinfo(result);
    ::close(sfd);
    sfd = -1;

    throw std::string(errfunc).append("(): ").append(::strerror(errno_));
}

/////////////////////////////////////////////////////////////////////////////
TCPSocket::~TCPSocket()
{
    ::close(sfd);
}

/////////////////////////////////////////////////////////////////////////////
TCPSocket::operator bool() const
{
    return sfd >= 0;
}

/////////////////////////////////////////////////////////////////////////////
bool TCPSocket::isPendingConnection()
{
    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(sfd, &readfds);
    return ::select(sfd + 1, &readfds, 0, 0, 0) > 0;
}

/////////////////////////////////////////////////////////////////////////////
int TCPSocket::accept(struct sockaddr *peer, socklen_t *len)
{
    int rv = ::accept(sfd, peer, len);
    return rv >= 0 ? rv : -errno;
}

/////////////////////////////////////////////////////////////////////////////
std::string TCPSocket::getAddr(char sep) const
{
    std::ostringstream os;
    os << localPort;
    return localIp + sep + os.str();
}

/////////////////////////////////////////////////////////////////////////////
void TCPSocket::reject()
{
    ::close(accept(0, 0));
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
