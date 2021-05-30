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

#include "SubscriptionManager.h"

#include "../Signal.h"
#include "../TaskStatistics.h"
#include "../Task.h"

#include <cstring>

#include "Session.h"
#include "Server.h"

BinaryProto::SubscriptionManager::SubscriptionManager(BinaryProto::Session *session, PdServ::Task const *task)
 : PdServ::SessionTask(task), session(session)
{
    const ::timespec *taskTime = nullptr;
    const PdServ::TaskStatistics *taskStatistics = nullptr;

    task->rxPdo(this, &taskTime, &taskStatistics);
    task->rxPdo(this, &taskTime, &taskStatistics);
}

void BinaryProto::SubscriptionManager::rxPdo()
{

    const ::timespec *taskTime = nullptr;
    const PdServ::TaskStatistics *taskStatistics = nullptr;

    while (task->rxPdo(this, &taskTime, &taskStatistics))
    {
        for (auto signal : signals)
        {
            const auto offset = session->server->getSignals().at(signal);
            std::memcpy(session->tx_buffer.data() + offset, signal->getValue(this), signal->memSize);
        }
    }
}


void BinaryProto::SubscriptionManager::newSignal(const PdServ::Signal* signal)
{
    session->pending_signals_.erase(signal);
    signals.insert(signal);
}
