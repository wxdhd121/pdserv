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

namespace PdServ
{
    class Signal;
} // namespace PdServ


namespace BinaryProto
{
class Server;

class SubscriptionManager : public PdServ::SessionTask {

public:
    SubscriptionManager(Server *server, PdServ::Task const *task) : PdServ::SessionTask(task), server(server)
    {}

    void newSignal(const PdServ::Signal*) override;
private:
    Server *server;
};

} // namespace BinaryProto

#endif  // BINARYPROTO_SUBSCRIPTIONMANAGER_H
