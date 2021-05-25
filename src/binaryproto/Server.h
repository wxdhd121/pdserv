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

#ifndef BINARYPROTO_SERVER_H
#define BINARYPROTO_SERVER_H


#include <log4cplus/logger.h>
#include <memory>
#include <mutex>
#include <unordered_set>
#include <time.h>

#include "../PThread.h"

namespace PdServ {
    class Main;
    class Task;
    class Config;
    class Parameter;
    class Signal;
    class Variable;
}

namespace net {
    class TCPServer;
}

namespace BinaryProto
{
class Session;

class Server : public pthread::Thread
{
    public:
    Server(const PdServ::Main *main, const PdServ::Config &config);
    ~Server();

    std::string getAddr(char sep = ':') const;

    log4cplus::Logger log;
    const PdServ::Main * const main;

    ::timespec const & getInverval() const
    {
        return time_interval;
    }

    class SessionSet
    {
        mutable std::mutex mutex;
        std::unordered_set<Session*> sessions;
    public:
        void add(std::unique_ptr<Session> session);
        void remove(Session* session);
        std::size_t size() const
        {
            std::lock_guard<std::mutex> lock(mutex);
            return sessions.size();
        }
        template<typename T>
        void iterate(T&& fn) const
        {
            std::lock_guard<std::mutex> lock(mutex);
            for(auto s: sessions)
                fn(s);
        }
        ~SessionSet();
    };

    void parameterChanged(const PdServ::Parameter *mainParam,
        size_t offset, size_t count);


private:
    void initial() override;
    void run() override;

    std::unique_ptr<net::TCPServer> server;
    std::string bindaddr;
    ::timespec time_interval;
    std::size_t maxConnections;
public:
    SessionSet sessions;
};

} // namespace BinaryProto


#endif // BINARYPROTO_SERVER_H
