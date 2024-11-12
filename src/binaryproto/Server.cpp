/*****************************************************************************
 *
 *  Copyright 2021 Bjarne von Horn (vh at igh dot de)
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

#include "Server.h"

#include <log4cplus/loggingmacros.h>

#include <algorithm>
#include <cstring>

#include "Session.h"

#include "../Main.h"
#include "../Signal.h"
#include "../Task.h"
#include "../TCP.h"


static ::timespec to_timespec(unsigned int nsecs, unsigned int secs)
{
    ::timespec ans;
    constexpr unsigned int secs_in_nsecs{1000000000};
    ans.tv_sec = secs + nsecs / secs_in_nsecs;
    ans.tv_nsec = nsecs % secs_in_nsecs;
    return ans;
}

BinaryProto::Server::Server(const PdServ::Main *main, const PdServ::Config &config)
    : pthread::Thread(), log(log4cplus::Logger::getInstance(LOG4CPLUS_TEXT("binaryproto"))),
    main(main),
    blocksize(config["blocksize"].toUInt()),
    time_interval(to_timespec(config["interval_in_ns"].toUInt(100000000), config["interval_in_s"].toUInt())),
    server(new net::TCPServer(5)),
    bindaddr(config["bindaddr"].toString()),
    maxConnections(config["maxconnections"].toUInt(0))
{
    if (blocksize == 0)
    {
        LOG4CPLUS_ERROR(log, LOG4CPLUS_TEXT("Blocksize must not be 0."));
        return;
    }
    size_t offset_in_bytes = 0;
    const PdServ::Config requested_signals = config["variables"];
    const auto tasks = main->getTasks();

    for(size_t n = 0; ; ++n)
    {
        const PdServ::Config s = requested_signals[n];
        if (! s)
            break;
        const std::string requested_signal_path = s["path"].toString();
        const unsigned int requested_bytesize = s["bytesize"].toUInt();
        if (! findAndAddSignal(requested_signal_path, requested_bytesize, offset_in_bytes, tasks))
        {
            signals = {};
            return;
        }
    }
    if (offset_in_bytes > blocksize)
    {
        LOG4CPLUS_ERROR(log,
            LOG4CPLUS_TEXT("Blocksize is too small. Missing bytes: ")
                << offset_in_bytes - blocksize);
        return;
    }
    start();
}

bool BinaryProto::Server::findAndAddSignal(const std::string& path, const unsigned int expected_size, size_t & offset_in_bytes, const std::list<const PdServ::Task*>& tasks)
{
    for(const auto task : tasks)
    {
        for (const auto available_signal : task->getSignals())
        {
            if (path == available_signal->path)
            {
                if (expected_size != available_signal->memSize)
                {
                    LOG4CPLUS_ERROR(log,
                        LOG4CPLUS_TEXT("Variable size mismatch, the variable is ")
                        << available_signal->memSize << LOG4CPLUS_TEXT(" bytes large but ")
                        << expected_size << LOG4CPLUS_TEXT(" bytes were expected"));
                    return false;
                }
                signals[available_signal] = offset_in_bytes;
                LOG4CPLUS_DEBUG(log, LOG4CPLUS_TEXT("Found Signal ") +
                    LOG4CPLUS_STRING_TO_TSTRING(available_signal->path) +
                    LOG4CPLUS_TEXT(" at offset (bytes) ") << offset_in_bytes);
                offset_in_bytes += available_signal->memSize;
                return true;
            }
        }
    }
    LOG4CPLUS_ERROR(log,
        LOG4CPLUS_TEXT("could not find variable ") + LOG4CPLUS_STRING_TO_TSTRING(path));
    return false;
}

BinaryProto::Server::~Server()
{
    terminate();
    join();
}

void BinaryProto::Server::run()
{
    if (!server)
        return;
    while (server->isPendingConnection()) {

        if (maxConnections > 0 and sessions.size() == maxConnections) {
            std::string name = server->reject();
            LOG4CPLUS_WARN(log,
                    LOG4CPLUS_TEXT("Maximum connection count reached. "
                        "Rejecting client connection attempt from ")
                    << LOG4CPLUS_STRING_TO_TSTRING(name));
            continue;
        }

        try {
            std::unique_ptr<BinaryProto::Session> session {new BinaryProto::Session(this, server.get())};
            session->setSockOpt(SOL_SOCKET, SO_KEEPALIVE, 1);
            session->setSockOpt(SOL_TCP, TCP_KEEPIDLE, 300);
            sessions.add(std::move(session));
        } catch (const std::string& s) {
            LOG4CPLUS_FATAL(log,
                    LOG4CPLUS_TEXT("Socket failure: ")
                    << LOG4CPLUS_STRING_TO_TSTRING(s));
        }
    }
}

void BinaryProto::Server::initial()
{
    LOG4CPLUS_INFO_STR(log, LOG4CPLUS_TEXT("Initializing BinaryProto server"));

    // Split bindaddr into interface and port
    std::string port, interface;
    const auto colon = bindaddr.rfind(':');
    if (colon == std::string::npos) {
        // No colon specified, assume bindaddr specifies port only
        port = bindaddr;
    } else {
        // split interface:port
        interface = bindaddr.substr(0, colon);
        port = bindaddr.substr(colon+1);
    }

    bool listen_ans = false;
    try {
        listen_ans = server->listenTo(interface, port);
    } catch (std::string const& s) {
        LOG4CPLUS_ERROR(log,
                LOG4CPLUS_TEXT("Socket failure: ")
                << LOG4CPLUS_STRING_TO_TSTRING(s));
    }
    if (listen_ans) {
        LOG4CPLUS_INFO(log,
        LOG4CPLUS_TEXT("Server started on ")
        << LOG4CPLUS_STRING_TO_TSTRING(server->getAddr()));
    } else {
        LOG4CPLUS_ERROR(log,
                LOG4CPLUS_TEXT("Port ") << LOG4CPLUS_STRING_TO_TSTRING(port)
                << LOG4CPLUS_TEXT(" is busy."));
        server.reset();
    }
}

void BinaryProto::Server::SessionSet::add(std::unique_ptr<BinaryProto::Session> session)
{
    if (!session)
        return;
    std::lock_guard<std::mutex> lock(mutex);
    sessions.insert(session.release());
}
void BinaryProto::Server::SessionSet::remove(Session* session)
{
    if (!session)
        return;
    std::lock_guard<std::mutex> lock(mutex);
    sessions.erase(session);
    shutdown_cv.notify_all();
}

BinaryProto::Server::SessionSet::~SessionSet()
{
    pthread::CancelationGuard cancel_guard;
    std::unique_lock<std::mutex> lock(mutex);
    for(auto session : sessions)
    {
        session->terminate();
    }
    // releases the mutex temporarily while waiting
    while(!sessions.empty())
        shutdown_cv.wait(lock);
}

std::string BinaryProto::Server::getAddr(char sep) const
{
    return server->getAddr(sep);
}
