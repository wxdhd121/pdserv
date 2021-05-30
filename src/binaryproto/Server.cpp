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


static std::forward_list<std::string> convertList(const PdServ::Config& config)
{
    std::forward_list<std::string> ans;
    for(size_t n = 0; ; n++)
    {
        PdServ::Config i = config[n];
        if (!i)
            break;
        ans.push_front(i.toString());
    }
    ans.reverse();
    return ans;
}

static ::timespec ms_to_timespec(unsigned int msecs)
{
    ::timespec ans;
    ans.tv_sec = msecs / 1000;
    ans.tv_nsec = (msecs % 1000) * 1'000'000;
    return ans;
}

BinaryProto::Server::Server(const PdServ::Main *main, const PdServ::Config &config)
    : pthread::Thread(), log(log4cplus::Logger::getInstance(LOG4CPLUS_TEXT("binaryproto"))),
    main(main), server(new net::TCPServer(5)),
    signals(this, config["blocksize"].toUInt(), convertList(config["signals"])),
    bindaddr(config["bindaddr"].toString()),
    time_interval(ms_to_timespec(config["interval_in_ms"]))
{
    start();
}

BinaryProto::Server::~Server()
{
    terminate();
    join();
}

void BinaryProto::Server::run()
{
    while (server->isPendingConnection()) {

        if (sessions.size() == maxConnections) {
            std::string name = server->reject();
            LOG4CPLUS_WARN(log,
                    LOG4CPLUS_TEXT("Maximum connection count reached. "
                        "Rejecting client connection attempt from ")
                    << LOG4CPLUS_STRING_TO_TSTRING(name));
            continue;
        }

        try {
            std::unique_ptr<BinaryProto::Session> session {new BinaryProto::Session(this, server.get(), signals.blocksize())};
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

    bool listen_ans;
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
    }
}

BinaryProto::Server::SubscribedSignals::SubscribedSignals(BinaryProto::Server *server, size_t blocksize, std::forward_list<std::string> names)
: data_(blocksize, 0)
{
    size_t offset_in_bytes = 0;
    const auto tasks = server->main->getTasks();
    subscription_managers.reserve(tasks.size());
    {
        size_t count = 0;
        for(auto it = names.cbegin(); it != names.cend(); it++)
            count++;
        map_.reserve(count);
    }
    for(const auto task : tasks)
    {
        subscription_managers.emplace_back(server, task);
        const auto current_task = &subscription_managers.back();
        for (const auto available_signal : task->getSignals())
        {
            names.remove_if([&](const std::string& requested_signal)
            {
                if (available_signal->path != requested_signal)
                    return false;
                available_signal->subscribe(current_task);
                map_.insert({available_signal,{offset_in_bytes, current_task}});
                LOG4CPLUS_DEBUG(server->log, LOG4CPLUS_TEXT("Subscribed Signal ") +
                    LOG4CPLUS_STRING_TO_TSTRING(available_signal->path) +
                    LOG4CPLUS_TEXT(" at offset (bytes) ") << offset_in_bytes);
                offset_in_bytes += available_signal->memSize;
                return true;
            });
        }
    }
    if (names.begin() != names.end())
    {
        LOG4CPLUS_ERROR(server->log, LOG4CPLUS_TEXT("The following signals couldn't be subscribed:"));
        for (const auto& name : names)
            LOG4CPLUS_ERROR(server->log, LOG4CPLUS_TEXT("   ") << name);
    }
}

void BinaryProto::Server::SubscribedSignals::rxPdo(const PdServ::Signal *signal)
{
    const auto attrs = map_.find(signal);
    if (attrs == map_.end())
        return;

    pthread::WriteLock lck(rwlock_);
    std::memcpy(data_.data() + attrs->second.offset_in_bytes, signal->getValue(attrs->second.task), signal->memSize);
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
    while(!sessions.empty())
        shutdown_cv.wait(lock);
}

BinaryProto::Server::SubscribedSignals::~SubscribedSignals()
{
    for (const auto signaltask : map_)
        signaltask.first->unsubscribe(signaltask.second.task);
}

std::string BinaryProto::Server::getAddr(char sep) const
{
    return server->getAddr(sep);
}
