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
#include <condition_variable>
#include <memory>
#include <mutex>
#include <list>
#include <unordered_map>
#include <unordered_set>
#include <time.h>

#include "../PThread.h"

namespace PdServ {
    class Main;
    class Config;
    class Signal;
    class Task;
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
    const size_t blocksize;
    const ::timespec time_interval;

    /** \brief Thread-Safe container for Sessions,
     * which deregister themselves at the end of their lifetime.
     */
    class SessionSet
    {
        mutable std::mutex mutex;
        mutable std::condition_variable shutdown_cv;
        // non-owning pointers
        std::unordered_set<Session*> sessions;
    public:

        void remove(Session* session);

        void add(std::unique_ptr<Session> session);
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

    /// \brief Mapping of Signals and their offset in the binary block.
    using SignalOffsetMap = std::unordered_map<const PdServ::Signal*, std::size_t>;

    const SignalOffsetMap & getSignals() const
    {
        return signals;
    }


    void removeSession(Session* session)
    {
        sessions.remove(session);
    }

private:
    void initial() override;
    void run() override;


    bool findAndAddSignal(const std::string& path, unsigned int expected_size, size_t & offset_in_bytes, const std::list<const PdServ::Task*>& tasks);

    std::unique_ptr<net::TCPServer> server;
    SignalOffsetMap signals;
    const std::string bindaddr;
    const std::size_t maxConnections;

    SessionSet sessions;
};

} // namespace BinaryProto


#endif // BINARYPROTO_SERVER_H
