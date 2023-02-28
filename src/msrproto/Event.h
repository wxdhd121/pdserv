/*****************************************************************************
 *
 *  $Id$
 *
 *  Copyright 2010-2019 Richard Hacker (lerichi at gmx dot net)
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

#ifndef MSREVENT_H
#define MSREVENT_H

#include "../Event.h"

namespace PdServ {
namespace impl {
namespace MsrProto {

class Session;
class XmlElement;

class Event {
    public:
        static bool toXml(Session* session,
                const PdServ::impl::EventData& eventData,
                XmlElement* parent = 0);

    private:
        static const char* getTagName(PdServ::impl::Event::Priority p);
        static const char* getPrioStr(PdServ::impl::Event::Priority p);
        static int         getPrioInt(PdServ::impl::Event::Priority p);
};


}  // namespace MsrProto
}  // namespace impl
}  // namespace PdServ

#endif //MSREVENT_H
