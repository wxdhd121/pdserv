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

#ifndef EVENT_H
#define EVENT_H

#include <string>
#include <ctime>
#include <vector>
#include <stdint.h>

namespace PdServ {

class Session;
class SessionTask;
class Config;
class Event;

class Event {
    public:
        enum Priority {
            Emergency, Alert, Critical, Error, Warning, Notice, Info, Debug
        };

        Event(const char *path, size_t nelem, const char * const *messages);

        ~Event();

        const std::string path;

        std::vector<uint32_t> seqNo;
        std::vector<struct timespec> setTime;
        std::vector<struct timespec> resetTime;
        std::vector<Priority> priority;

        const size_t nelem;
        const char * const * message;

    private:
};

struct EventData {
    EventData();

    const Event* event;
    uint32_t seqNo;
    size_t index;
    Event::Priority priority;
    bool state;
    struct timespec time;
};

}

#endif //EVENT_H
