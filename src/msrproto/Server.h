/*****************************************************************************
 *
 *  $Id$
 *
 *  Copyright 2010 Richard Hacker (lerichi at gmx dot net)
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

#ifndef MSRSERVER_H
#define MSRSERVER_H

#include <atomic>
#include <condition_variable>
#include <set>
#include <list>
#include <mutex>
#include <string>
#include <log4cplus/logger.h>

#include "../PThread.h"
#include "../SessionStatistics.h"
#include "../Config.h"
#include "../DataType.h"
#include "DirectoryNode.h"

namespace PdServ {
namespace impl {
    class Main;
    class Task;
    class Parameter;
    class Signal;
    class Variable;


namespace net {
    class TCPServer;
}

namespace MsrProto {

class Session;
class Parameter;
class Channel;

class Server: public pthread::Thread {
    public:
        enum State
        {
            Init,
            Running,
            Stopped,
        };

        Server(const PdServ::impl::Main *main, const PdServ::impl::Config &config);
        ~Server();

        // return: string <IP><sep><port> of connection
        std::string getAddr(char sep = ':') const;

        void broadcast(Session *s, const struct timespec& ts,
                const std::string& action, const std::string& text);

        void setAic(const Parameter*);
        void parameterChanged(const PdServ::impl::Parameter*,
                size_t startIndex, size_t n,
                const char* data, const struct timespec* time);

        void sessionClosed(Session *s);

        void getSessionStatistics(
                std::list<PdServ::impl::SessionStatistics>& stats) const;

        const PdServ::impl::Main * const main;
        log4cplus::Logger log;
        bool active() const { return state_ == Running; }

        typedef std::vector<const Channel*> Channels;
        typedef std::vector<const Parameter*> Parameters;

        const Channels& getChannels() const;
        const Channel * getChannel(size_t) const;
        void listDir(PdServ::impl::Session *, XmlElement& xml,
                const std::string& path, bool hex, bool noderived) const;

        const Parameters& getParameters() const;
        const Parameter * getParameter(size_t) const;
        const Parameter * find(const PdServ::impl::Parameter *p) const;
        size_t getMaxInputBufferSize() const;

        template <typename T>
            const T * find(const std::string& path) const;

    private:
        std::set<Session*> sessions;

        std::string bindaddr;

        bool itemize;   // Split multidimensional variables to scalars
        std::atomic_int state_;
        bool m_broadcast;

        DirectoryNode variableDirectory;
        DirectoryNode* insertRoot;

        size_t maxConnections;
        size_t maxInputBufferSize;

        Channels channels;
        Parameters parameters;

        typedef std::map<const PdServ::impl::Parameter *, const Parameter*>
            ParameterMap;
        ParameterMap parameterMap;

        mutable std::mutex mutex;
        std::condition_variable startup_cv;

        net::TCPServer *server;

        // Reimplemented from pthread::Thread
        void initial();
        void run();
        void final();

        int listenTo(const std::string& interface, const std::string& port);

        void createChannels(DirectoryNode* baseDir,
                const PdServ::impl::Task* task);
        void createParameters(DirectoryNode* baseDir);

        struct CreateVariable {
            CreateVariable(Server* server, DirectoryNode* baseDir,
                    const PdServ::impl::Variable* var);
            CreateVariable(const CreateVariable& other);
            virtual ~CreateVariable() {}

            void newDimension(
                    const PdServ::impl::DataType& dtype,
                    const PdServ::impl::DataType::DimType& dim,
                    size_t dimIdx, size_t elemIdx,
                    CreateVariable& c, size_t offset);
            void newField(const PdServ::impl::DataType::Field *field,
                    CreateVariable& c, size_t offset);
            bool newVariable(
                    const PdServ::impl::DataType& dtype,
                    const PdServ::impl::DataType::DimType& dim,
                    size_t dimIdx, size_t elemIdx, size_t offset) const;
            virtual bool createVariable(
                    const PdServ::impl::DataType& dtype,
                    const PdServ::impl::DataType::DimType& dim,
                    size_t offset) const = 0;

            std::string path() const;

            std::string name;

            const CreateVariable* const parent;
            Server* const server;
            DirectoryNode* const baseDir;
            const PdServ::impl::Variable* const var;
        };

        struct CreateChannel: CreateVariable {
            CreateChannel(Server* server, DirectoryNode* baseDir,
                    const PdServ::impl::Signal* s);

            bool createVariable(
                    const PdServ::impl::DataType& dtype,
                    const PdServ::impl::DataType::DimType& dim,
                    size_t offset) const;
        };

        struct CreateParameter: CreateVariable {
            CreateParameter(Server* server, DirectoryNode* baseDir,
                    const PdServ::impl::Parameter* p);

            bool createVariable(
                    const PdServ::impl::DataType& dtype,
                    const PdServ::impl::DataType::DimType& dim,
                    size_t offset) const;

            mutable Parameter* parentParameter;
        };
};

/////////////////////////////////////////////////////////////////////////////
template <typename T>
const T *Server::find(const std::string &p) const
{
    if (p.empty() or p[0] != '/')
        return 0;

    const DirectoryNode *node = variableDirectory.find(p, 1);
    return node ? dynamic_cast<const T*>(node) : 0;
}

}  // namespace MsrProto
}  // namespace impl
}  // namespace PdServ
#endif //MSRSERVER_H
