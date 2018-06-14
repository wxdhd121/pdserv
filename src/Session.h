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

#ifndef SESSION_H
#define SESSION_H

#include <ctime>
#include <streambuf>
#include <unistd.h>
#include <string>
#include <map>
#include <sasl/sasl.h>

#include "config.h"

#ifdef GNUTLS_FOUND
#include <gnutls/gnutls.h>
#endif

struct Blacklist;

namespace log4cplus {
    class Logger;
}

namespace PdServ {

class Main;
class SASLServer;

class Session: public std::streambuf {
    public:
        Session(const Main *main, 
                log4cplus::Logger& log,
                size_t bufsize = 4096);
        virtual ~Session();

        const Main * const main;

        // These members are used by ::Main to organize events
        size_t eventId;
        size_t eventHistoryId;  // history pointer to use
        struct timespec eventHistoryTime; // time of last history event

        bool eof() const;

#ifdef GNUTLS_FOUND
        static int gnutls_verify_client(gnutls_session_t);
#endif

    protected:
        struct timespec connectedTime;

        int startTLS();
        const char* saslMechanisms();
        bool saslProcess(const char* mech,
                const char* clientout, const std::string** serverout);
        void saslDispose();

        virtual ssize_t write(const void* buf, size_t len) = 0;
        virtual ssize_t read(       void* buf, size_t len) = 0;

        virtual std::string peerAddr(char sep) const = 0;
        virtual std::string localAddr(char sep) const = 0;

    private:
        bool p_eof;
        enum {NoTLS, InitTLS, RunTLS} state;

        log4cplus::Logger& log;

        int flush(bool partial);

        static const int saslServerInit;

        sasl_conn_t *conn;

        // Reimplemented from std::streambuf
        int overflow(int c);
        std::streamsize xsputn(const char* s, std::streamsize n);
        int sync();

        int underflow();
        std::streamsize xsgetn(char* s, std::streamsize n);

        // Required for base64 coded string
        std::string sasl_reply;

        typedef std::map<std::string, std::string> SaslParam;
        SaslParam saslParam;

        static const size_t CB_SIZE = 3;
        sasl_callback_t sasl_callbacks[CB_SIZE];

        bool saslInit();

        // static SASL callbacks
        static int sasl_log(void *context, int level, const char* message);
        static int sasl_getopt(void *context,
                const char *plugin_name,
                const char *option,
                const char **result, unsigned *len);

#ifdef GNUTLS_FOUND
        gnutls_session_t tls_session;
        const Blacklist* blacklist;

        static ssize_t gnutls_pull_func(
                gnutls_transport_ptr_t, void*, size_t);
        static ssize_t gnutls_push_func(
                gnutls_transport_ptr_t, const void*, size_t);
#endif
};

}
#endif //SESSION_H
