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

#ifndef LIB_MAIN_H
#define LIB_MAIN_H

#include <set>
#include <list>

#include "../Main.h"
#include "../Event.h"


namespace PdServ {
namespace impl {
    class Signal;
    class DataType;

namespace lib {

struct EventData;
class Parameter;
class Session;
class Signal;
class Event;
class Task;

class Main: public PdServ::impl::Main, public pthread::Thread {
    public:
        Main( const char *name, const char *version,
                int (*gettime)(struct timespec*));
        ~Main();

        void setConfigFile(const char *file);
        int setup();

        Task* addTask(double sampleTime, const char *name);

        Event* addEvent(const char *path,
                size_t nelem, const char * const *messages);
        void setEvent(const Event* event, size_t element,
                PdServ::impl::Event::Priority prio, const timespec* t);
        void resetEvent(const Event* event, size_t element, const timespec* t);

        void setParameterWriteLock(
                void(*fn)(int state, void* priv_data), void* priv_data);
        Parameter* addParameter( const char *path,
                unsigned int mode, const PdServ::impl::DataType& datatype,
                void *addr, size_t n, const size_t *dim);

        int getValue(const Signal* s, void* dst, struct timespec* time);

        static const double bufferTime;


        // Throws RtProcessExited if pdserv_exit() has been called
        void sleep(int msecs) const;

    private:
        typedef std::list<Task*> TaskList;
        TaskList task;

        void (*writelock_cb)(int, void*) = nullptr;
        void *writelock_data = nullptr;

        int setParameterValue(const Parameter* p,
                size_t offset, size_t len, struct timespec* mtime) const;

        pthread::Mutex sdoMutex;
        int ipcRx = -1;
        int ipcTx = -1;
        int terminatePipe = -1;
        int nrtFeedbackPipe = -1;
        bool ipc_error;

        int pid;
        std::string configFile;
        PdServ::impl::Config m_config;

        size_t shmem_len = 0;
        void *shmem = nullptr;

        char* signalData;

        /* Structure where event changes are written to in shmem */
        struct EventData * volatile *eventDataWp;       // Pointer to next
                                                        // write location
        struct EventData *eventDataStart; // First valid block
        struct EventData *eventDataEnd;   // Last valid block
        pthread::Mutex eventMutex;

        char *parameterData;

        int (* const rttime)(struct timespec*);

        typedef std::list<Event*> EventList;
        EventList events;

        typedef std::list<Parameter*> ParameterList;
        ParameterList parameters;

        int readConfiguration();

        // Reimplemented from PdServ::impl::Main
        int prefork_init();
        int postfork_rt_setup();
        int postfork_nrt_setup();
        // can throw RtProcessExited
        void postfork_nrt_subscribe_persistent_signals();
        int gettime(struct timespec *) const;
        std::list<const PdServ::impl::Task*> getTasks() const;
        std::list<const PdServ::impl::Event*> getEvents() const;
        std::list<const PdServ::impl::Parameter*> getParameters() const;
        void prepare(PdServ::impl::Session *session) const;
        void cleanup(const PdServ::impl::Session *session) const;
        const PdServ::impl::Event *getNextEvent(const PdServ::impl::Session* session,
                size_t *index, bool *state, struct timespec *t) const;
        void initializeParameter(PdServ::impl::Parameter* p,
                const char* data, const struct timespec* mtime,
                const PdServ::impl::Signal* s);
        bool getPersistentSignalValue(const PdServ::impl::Signal *s,
                char* buf, struct timespec* time);
        PdServ::impl::Parameter* findParameter(const std::string& path) const;
        PdServ::impl::Config config(const char*) const;
        int setValue(const PdServ::impl::ProcessParameter* p,
                const char* buf, size_t offset, size_t count,
                const char** value, const struct timespec**);

        // Reimplemented from pthread::Thread
        void run();
        void final();
};

}  // namespace lib
}  // namespace impl
}  // namespace PdServ
#endif // LIB_MAIN_H
