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

#include "Session.h"

#include <time.h>
#include "../Main.h"
#include "../Signal.h"
#include "../Task.h"

#include "SubscriptionManager.h"
#include "Server.h"

static ::timespec TsAdd(const ::timespec &ts1, const ::timespec &ts2);

static std::unordered_set<const PdServ::Signal*> transformSignals(BinaryProto::Server::SignalOffsetMap const& signals)
{
    std::unordered_set<const PdServ::Signal*> ans;
    ans.reserve(signals.size());
    for (const auto& signal : signals)
        ans.insert(signal.first);
    return ans;
}

BinaryProto::Session::Session(Server* s, net::TCPServer* tcp)
    : net::TCPSession(tcp), PdServ::Session(s->main, s->log), server(s),
    pending_signals_(transformSignals(server->getSignals())),
    managers_(this, server->getSignals()),
    tx_buffer(server->blocksize, 0)
{

    detach();
}

BinaryProto::Session::~Session() = default;

void BinaryProto::Session::initial()
{

    while(! pending_signals_.empty())
    {
        managers_.rxPdo();
        sleep(50);
    }

}

void BinaryProto::Session::final()
{
    // make server forget us
    server->removeSession(this);
    server = nullptr;
}

void BinaryProto::Session::run()
{
    static constexpr clockid_t used_clock = CLOCK_MONOTONIC;
    ::timespec next_timepoint;
    for(;;)
    {
        ::clock_gettime(used_clock, &next_timepoint);
        next_timepoint = TsAdd(next_timepoint, server->time_interval);
        managers_.rxPdo();
        if (writeData(tx_buffer.data(), tx_buffer.size()) < 0)
            break;

        clock_nanosleep(used_clock, TIMER_ABSTIME, &next_timepoint, nullptr);
    }
}

static ::timespec TsAdd(const ::timespec &ts1, const ::timespec &ts2)
{
    static constexpr int NS_IN_SEC = 1'000'000'000;
    ::timespec tr;
    // Add the two timespec variables
    tr.tv_sec = ts1.tv_sec + ts2.tv_sec;
    tr.tv_nsec = ts1.tv_nsec + ts2.tv_nsec;
    // Check for nsec overflow
    if (tr.tv_nsec >= 1'000'000'000)
    {
        tr.tv_sec++;
        tr.tv_nsec = tr.tv_nsec - NS_IN_SEC;
    }
    return tr;
}

std::string BinaryProto::Session::localAddr(char sep) const
{
    return server->getAddr(sep);
}

BinaryProto::Session::SubscriptionManagerMap::SubscriptionManagerMap(BinaryProto::Session * session, const std::unordered_map<const PdServ::Signal*, size_t> & signals)
{
    for (const auto signal : signals)
    {
        const auto m = managers_.find(signal.first->task);
        if (m == managers_.end())
            managers_[signal.first->task] = new SubscriptionManager(session, signal.first->task);
        signal.first->subscribe(managers_[signal.first->task]);
    }
}

void BinaryProto::Session::SubscriptionManagerMap::rxPdo()
{
    for (const auto& manager : managers_)
        manager.second->rxPdo();
}

BinaryProto::Session::SubscriptionManagerMap::~SubscriptionManagerMap()
{
    for (const auto& manager : managers_)
    {
        for (const auto signal : manager.second->getSignals())
            signal->unsubscribe(manager.second);
        delete manager.second;
    }
}
