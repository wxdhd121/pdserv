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

#include "Server.h"

#include <log4cplus/loggingmacros.h>

#include "../TCP.h"

BinaryProto::Server::~Server()
{
    terminate();
    join();
}

void BinaryProto::Server::run()
{

}

void BinaryProto::Server::initial()
{
    LOG4CPLUS_INFO_STR(log, LOG4CPLUS_TEXT("Initializing BinaryProto server"));

    // Split bindaddr into interface and port
    std::string port, interface;
    const auto colon = bindaddr.rfind(':');
    if (colon == std::string::npos) {
        // No colon specified, assume bindaddr specifies port only
        port = bindaddr;
    } else {
        // split interface:port
        interface = bindaddr.substr(0, colon);
        port = bindaddr.substr(colon+1);
    }

    bool listen_ans;
    try {
        listen_ans = server->listenTo(interface, port);
    } catch (std::string const& s) {
        LOG4CPLUS_ERROR(log,
                LOG4CPLUS_TEXT("Socket failure: ")
                << LOG4CPLUS_STRING_TO_TSTRING(s));
    }
    if (listen_ans) {
        LOG4CPLUS_INFO(log,
        LOG4CPLUS_TEXT("Server started on ")
        << LOG4CPLUS_STRING_TO_TSTRING(server->getAddr()));
    } else {
        LOG4CPLUS_ERROR(log,
                LOG4CPLUS_TEXT("Port ") << LOG4CPLUS_STRING_TO_TSTRING(port)
                << LOG4CPLUS_TEXT(" is busy."));
    }
}

BinaryProto::Server::Server(const PdServ::Main *main, const PdServ::Config &config)
    : log(log4cplus::Logger::getInstance(LOG4CPLUS_TEXT("binaryproto"))),
    main(main), server(new net::TCPServer(5))
{

}
