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

#include "../Event.h"
#include "Session.h"
#include "Event.h"
#include "XmlElement.h"

using namespace MsrProto;

/////////////////////////////////////////////////////////////////////////////
bool Event::toXml(Session* session, const PdServ::EventData& eventData,
        XmlElement* parent)
{
    const PdServ::Event* event = eventData.event;

    if (event) {
        const char* tag =
            eventData.state ? levelString(eventData.priority) : "reset";
        XmlElement msg(
                parent ? parent->createChild(tag) : session->createElement(tag));

        XmlElement::Attribute(msg, "name").setEscaped(event->path);
        if (event->nelem > 1)
            XmlElement::Attribute(msg, "index") << eventData.index;
        XmlElement::Attribute(msg, "seq") << eventData.seqNo;
        XmlElement::Attribute(msg, "prio") << (int(eventData.priority)-1);
        XmlElement::Attribute(msg, "time") << eventData.time;
        if (eventData.state
                and event->message and event->message[eventData.index])
            XmlElement::Attribute(msg, "text")
                .setEscaped(event->message[eventData.index]);
    }

    return event;
}

/////////////////////////////////////////////////////////////////////////////
const char *Event::levelString(PdServ::Event::Priority priority)
{
    switch (priority)
    {
        case PdServ::Event::Emergency:
        case PdServ::Event::Alert:
        case PdServ::Event::Critical:
            return "crit_error";
        case PdServ::Event::Error:
            return "error";
        case PdServ::Event::Warning:
            return "warn";
        case PdServ::Event::Notice:
        case PdServ::Event::Info:
        case PdServ::Event::Debug:
            return "info";
        default:
            break;
    }

    return "message";
}
