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

#ifndef BINARYPROTO_SUBSCRIPTIONMANAGER_H
#define BINARYPROTO_SUBSCRIPTIONMANAGER_H

#include "../SessionTask.h"

#include <unordered_set>

namespace PdServ
{
    class Signal;
    class Task;
} // namespace PdServ


namespace BinaryProto
{
class Session;

class SubscriptionManager : public PdServ::SessionTask {

public:
    SubscriptionManager(Session *session, PdServ::Task const *task);

    void rxPdo();

    void newSignal(const PdServ::Signal*) override;
    const std::unordered_set<const PdServ::Signal*> & getSignals() const
    {
        return signals;
    }

private:
    Session *session;
    std::unordered_set<const PdServ::Signal*> signals;
};

} // namespace BinaryProto

#endif  // BINARYPROTO_SUBSCRIPTIONMANAGER_H
