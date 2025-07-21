/*****************************************************************************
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

#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

namespace PdServ {

class Event {
    public:
        enum Priority {
            Reset, Emergency, Alert, Critical, Error, Warning, Notice, Info,
            Debug
        };

        Event(const char *path, size_t nelem);
        Event() = delete;
        ~Event();

        void setTexts(const char * const *messages);

        const std::string path;

        size_t nelem() const {
            return messages.size();
        }
        std::vector<std::string> messages;
};

struct EventData {
    const Event* event;
    uint32_t seqNo;
    size_t index;
    Event::Priority priority;
    bool state;
    struct timespec time;
};

}

#endif //EVENT_H
