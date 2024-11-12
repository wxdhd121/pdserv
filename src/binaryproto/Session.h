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
#include <unordered_map>
#include <unordered_set>
#include <memory>
#include <vector>

#include "../Session.h"
#include "../PThread.h"
#include "../TCP.h"

namespace PdServ {
    class Main;
    class Task;
    class Config;
    class Parameter;
    class Signal;
    class Variable;
}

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

    friend class SubscriptionManager;

    class SubscriptionManagerMap
    {
    public:
        SubscriptionManagerMap(Session * session, const std::unordered_map<const PdServ::Signal*, size_t> & signals);
        // disable copying and moving
        SubscriptionManagerMap(SubscriptionManagerMap&&) = delete;
        SubscriptionManagerMap(SubscriptionManagerMap const&) = delete;
        SubscriptionManagerMap& operator=(SubscriptionManagerMap&&) = delete;
        SubscriptionManagerMap& operator=(SubscriptionManagerMap const&) = delete;

        void rxPdo();

    private:
        struct SMDeleter
        {
            // will unsubscribe() signals before deleting the manager
            void operator()(SubscriptionManager *) const;
        };
        using SMPtr = std::unique_ptr<SubscriptionManager, SMDeleter>;
        std::unordered_map<const PdServ::Task*, SMPtr> managers_;
    };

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

    Server* server;
    std::unordered_set<const PdServ::Signal*> pending_signals_;
    SubscriptionManagerMap managers_;
    std::vector<char> tx_buffer;
};

} // namespace BinaryProto


#endif // BINARYPROTO_SESSION_H
