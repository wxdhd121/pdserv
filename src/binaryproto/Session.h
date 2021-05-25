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

#ifndef BINARYPROTO_SESSION_H
#define BINARYPROTO_SESSION_H

#include <time.h>
#include <atomic>
#include <unordered_set>
#include <memory>

#include "../Session.h"
#include "../PThread.h"
#include "../TCP.h"

namespace BinaryProto
{
class Server;
class SubscriptionManager;

class Session:
    public net::TCPSession,
    public PdServ::Session
{
public:
    Session(Server* s, net::TCPServer* tcp);
    ~Session();

    void terminateAndForgetServer()
    {
        server = nullptr;
        terminate();
    }

private:
    void initial() override;
    void run() override;
    void final() override;


    // Reimplemented from PdServ::Session
    ssize_t write(const void* buf, size_t len) override
    {
        return writeData(buf, len);
    }
    ssize_t read(void* buf, size_t len) override
    {
        return readData(buf, len);
    }
    std::string peerAddr(char sep) const override
    {
        return getAddr(sep);
    }
    std::string localAddr(char sep) const override;

    std::atomic<Server*> server;
    std::unordered_set<std::unique_ptr<SubscriptionManager>> subscription_managers;
};

} // namespace BinaryProto


#endif // BINARYPROTO_SESSION_H
