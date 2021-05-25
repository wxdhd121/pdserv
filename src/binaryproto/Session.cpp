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

::timespec TsAdd(const ::timespec *ts1, const ::timespec *ts2);

BinaryProto::Session::Session(Server* s, net::TCPServer* tcp)
    : net::TCPSession(tcp), PdServ::Session(s->main, s->log)
{
    const auto tasks = s->main->getTasks();
    subscription_managers.reserve(tasks.size());
    for (auto task_ptr : tasks)
    {
        subscription_managers.emplace(new SubscriptionManager(this, task_ptr));
    }

    detach();
}

BinaryProto::Session::~Session() = default;

void BinaryProto::Session::final()
{
    if (auto s = server.load())
    {
        // make server forget us
        s->sessions.remove(this);
        server = nullptr;
    }
}

void BinaryProto::Session::run()
{
    static constexpr clockid_t used_clock = CLOCK_MONOTONIC;
    ::timespec next_timepoint;
    while(const auto s = server.load())
    {
        ::clock_gettime(used_clock, &next_timepoint);
        next_timepoint = TsAdd(next_timepoint, s->getInverval());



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
    return server.load()->getAddr(sep);
}
