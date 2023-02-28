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

#ifndef BUDDY_MAIN_H
#define BUDDY_MAIN_H

#include "../Main.h"
#include "fio_ioctl.h"
#include <set>
#include <log4cplus/logger.h>

namespace PdServ {
    class Session;
    class Signal;
    class Config;
}

class Signal;
class Parameter;
class ProcessParameter;
class Task;
class Event;
class EventQ;

class Main: public PdServ::impl::Main {
    public:
        Main(const struct app_properties& p,
                const PdServ::impl::Config& config, int fd);
        ~Main();

        int serve();

        int setParameter(const char* dataPtr,
                size_t len, struct timespec *mtime) const;

        void getValue(
                const Signal* signal, void* dest, struct timespec* t) const;

    private:
        const struct app_properties &app_properties;
        log4cplus::Logger log;
        PdServ::impl::Config m_config;
        const int pid;
        const int fd;

        Task *mainTask;

        bool getVariable(int type, size_t index, struct signal_info &si);

        char *parameterBuf;
        void *shmem;
        const char *photoAlbum;
        int readPointer;
        unsigned int *photoReady;
        unsigned int photoCount;

        size_t *readyList;

        EventQ *eventQ;

        typedef std::list<Event*> EventList;
        EventList events;

        typedef std::set<int> EventSet;
        EventSet eventSet;

        typedef std::list<Parameter*> ParameterList;
        ParameterList parameters;

        int postfork_nrt_setup();

        // Reimplemented from PdServ::impl::Main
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
                const char* buf, size_t offset, size_t count);
};

#endif // BUDDY_MAIN_H
