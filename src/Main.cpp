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

#include "config.h"
#include "Debug.h"

#include <cerrno>
#include <cstdio>       // fread(), fileno()
#include <unistd.h>     // fork(), getpid(), chdir, sysconf, close, fstat()
                        // stat()
#include <signal.h>     // signal()
#include <limits.h>     // _POSIX_OPEN_MAX
#include <sys/types.h>  // umask(), fstat(), stat(), opendir()
#include <sys/stat.h>   // umask(), fstat(), stat()
#include <sys/time.h>   // gettimeofday()
#include <dirent.h>     // opendir(), readdir()
#include <iomanip>      // std::setw(), std::setfill()
#include <algorithm>    // std::copy()
#include <iterator>     // std::back_inserter()
#include <memory>
#include <set>

#include <pdserv.h>     // pdserv_full_version

#undef USE_GETTEXT
#ifdef USE_GETTEXT
#include <libintl.h>    // gettext()
#include <locale.h>     // setlocale()
#else
#define gettext(s) (s)
#endif

#include <log4cplus/syslogappender.h>
#include <log4cplus/consoleappender.h>
#include <log4cplus/streams.h>
#include <log4cplus/configurator.h>
#include <log4cplus/loggingmacros.h>
#include <log4cplus/version.h>

#include "Exceptions.h"
#include "Main.h"
#include "Task.h"
#include "Signal.h"
#include "ProcessParameter.h"
#include "Database.h"
#include "Config.h"
#include "Event.h"
#include "Session.h"
//#include "etlproto/Server.h"
#include "msrproto/Server.h"
#include "binaryproto/Server.h"

#ifndef _GNU_SOURCE
#    define _GNU_SOURCE
#endif
#include <string.h>     // basename()

#ifdef GNUTLS_FOUND
#include "TLS.h"
log4cplus::Logger tlsLogger;
#endif

#if __cplusplus < 201402L
namespace std {
    template <typename T, typename... Args>
    std::unique_ptr<T> make_unique(Args&&... args) {
        return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
    }
}
#endif

using namespace PdServ;

/////////////////////////////////////////////////////////////////////////////
inline bool operator== (const struct timespec& t1, const struct timespec& t2)
{
    return t1.tv_sec == t2.tv_sec and t1.tv_nsec == t2.tv_nsec;
}

inline bool operator< (const struct timespec& t1, const struct timespec& t2)
{
    return (t1.tv_sec < t2.tv_sec
                or (t1.tv_sec == t2.tv_sec and t1.tv_nsec < t2.tv_nsec));
}

/////////////////////////////////////////////////////////////////////////////
inline bool operator! (const struct timespec& t)
{
    return !(t.tv_sec or t.tv_nsec);
}

/////////////////////////////////////////////////////////////////////////////
struct Main::EventInstance {
    const PdServ::Event* event;
    size_t index;
    Event::Priority priority;
    uint32_t seqNo;
    struct timespec time;
    bool state;

    bool operator()(const EventInstance* a, const EventInstance* b) const {
        return a->time < b->time
            or (a->time == b->time and int(a->seqNo - b->seqNo) < 0);
    }

    operator EventData() const {
        EventData d = {
            this->event,
            this->seqNo,
            this->index,
            this->priority,
            this->state,
            this->time
        };
        return d;
    }

    friend std::ostream& operator<<(std::ostream& os, const EventInstance& i) {
        os
            << i.event
            << ' ' << i.index
            << ' ' << i.priority
            << ' ' << i.seqNo
            << ' ' << i.state;
        return os;
    }
};

namespace std {
    std::ostream& operator<< (std::ostream& os, const timespec& ts)
    {
        char fill = os.fill('0');
        std::streamsize width = os.width(9);
        os << ts.tv_sec << '.' << ts.tv_nsec;
        os.width(width);
        os.fill(fill);
        return os;
    }
}

/////////////////////////////////////////////////////////////////////////////
Main::Main(const std::string& name, const std::string& version):
    name(name), version(version),
    parameterLog(
            log4cplus::Logger::getInstance(LOG4CPLUS_TEXT("parameter"))),
    eventLog(log4cplus::Logger::getInstance(LOG4CPLUS_TEXT("event")))
#ifdef GNUTLS_FOUND
    ,
    tlsSessionDB(&tls_mutex, TLS_DB_SIZE)
#endif
{
    msrproto = 0;

#ifdef USE_GETTEXT
    // for gettext()
    setlocale(LC_ALL, "");
    textdomain(name.c_str());
#endif
}

/////////////////////////////////////////////////////////////////////////////
Main::~Main()
{
#ifdef GNUTLS_FOUND
    destroyTLS();
#endif
    for (std::set<EventInstance*>::iterator it = danglingInstances.begin();
            it != danglingInstances.end(); ++it)
        delete *it;

    for (EventInstanceMap::iterator it = eventMap.begin();
            it != eventMap.end(); ++it)
        delete it->second;
}

/////////////////////////////////////////////////////////////////////////////
void Main::setupLogging(const std::string& configFile)
{
#ifdef PDS_DEBUG
    consoleLogging();
#endif

    unsigned int history = config("eventhistory").toUInt(100);
    eventInstance.resize(history);
    eventPtr = &eventInstance[0];

    if (config("logging")) {
        typedef std::basic_istringstream<log4cplus::tchar> tistringstream;
        tistringstream is(
                LOG4CPLUS_STRING_TO_TSTRING(config("logging").toString()));
        log4cplus::PropertyConfigurator(is).configure();
    }
    else {
        syslogLogging();
    }

    LOG4CPLUS_INFO(log4cplus::Logger::getRoot(),
            LOG4CPLUS_TEXT("Started application ")
            << LOG4CPLUS_STRING_TO_TSTRING(name)
            << LOG4CPLUS_TEXT(", Version ")
            << LOG4CPLUS_STRING_TO_TSTRING(version));

    LOG4CPLUS_INFO(log4cplus::Logger::getRoot(),
            LOG4CPLUS_TEXT("Using PdServ version ")
            << LOG4CPLUS_STRING_TO_TSTRING(pdserv_full_version));

    if (!configFile.empty())
        LOG4CPLUS_INFO(log4cplus::Logger::getRoot(),
                LOG4CPLUS_TEXT("Using configuration: ")
                << LOG4CPLUS_STRING_TO_TSTRING(configFile));
}

/////////////////////////////////////////////////////////////////////////////
void Main::consoleLogging()
{
    log4cplus::BasicConfigurator::doConfigure();
//    log4cplus::SharedAppenderPtr cerr(new log4cplus::ConsoleAppender(true));
//    cerr->setLayout(
//        std::auto_ptr<log4cplus::Layout>(new log4cplus::PatternLayout(
//                LOG4CPLUS_TEXT("%D %p %c %x: %m"))));
//
//    log4cplus::Logger::getRoot().addAppender(cerr);
}

/////////////////////////////////////////////////////////////////////////////
void Main::syslogLogging()
{
    log4cplus::helpers::Properties p;
    p.setProperty(LOG4CPLUS_TEXT("ident"),
            LOG4CPLUS_STRING_TO_TSTRING(name));
    p.setProperty(LOG4CPLUS_TEXT("facility"),LOG4CPLUS_TEXT("local0"));

    log4cplus::SharedAppenderPtr appender( new log4cplus::SysLogAppender(p));
#if LOG4CPLUS_VERSION > LOG4CPLUS_MAKE_VERSION(1,2,0)
    appender->setLayout(std::make_unique<log4cplus::PatternLayout>(
            LOG4CPLUS_TEXT("%-5p %c <%x>: %m")));
#else
    appender->setLayout(
            std::auto_ptr<log4cplus::Layout>(new log4cplus::PatternLayout(
                    LOG4CPLUS_TEXT("%-5p %c <%x>: %m"))));
#endif

    log4cplus::Logger root = log4cplus::Logger::getRoot();
    root.addAppender(appender);
    root.setLogLevel(log4cplus::INFO_LOG_LEVEL);
}

/////////////////////////////////////////////////////////////////////////////
int Main::gettime(struct timespec* t) const
{
    return localtime(t);
}

/////////////////////////////////////////////////////////////////////////////
int Main::localtime(struct timespec* t)
{
    struct timeval tv;

    if (::gettimeofday(&tv, 0))
        return errno;
    t->tv_sec = tv.tv_sec;
    t->tv_nsec = tv.tv_usec * 1000;

    return 0;
}

/////////////////////////////////////////////////////////////////////////////
void Main::startServers()
{
    log4cplus::Logger logger = log4cplus::Logger::getRoot();

#ifdef GNUTLS_FOUND
    if (const int ret = setupTLS(config("tls"), logger)) {
        LOG4CPLUS_FATAL_STR(logger,
                LOG4CPLUS_TEXT("Fatal TLS error."));
        throw PdServ::Errno(ret);
    }
#endif

    setupAccessControl(config("access"));

    LOG4CPLUS_INFO_STR(log4cplus::Logger::getRoot(),
            LOG4CPLUS_TEXT("Starting servers"));

    msrproto   = new   MsrProto::Server(this, config("msr"));
    // Start all BinaryProto instances
    const Config all_binary_config = config("binaryproto");
    for(size_t n = 0; ; ++n)
    {
        const Config c = all_binary_config[n];
        if (!c)
            break;
        binaryproto_instances.emplace_back(new BinaryProto::Server(this, c));
    }
//    EtlProto::Server etlproto(this);
}

/////////////////////////////////////////////////////////////////////////////
void Main::stopServers()
{
    delete msrproto;
    for(auto & binaryproto : binaryproto_instances)
        binaryproto.reset();

    savePersistent();

    LOG4CPLUS_INFO_STR(log4cplus::Logger::getRoot(),
            LOG4CPLUS_TEXT("Shut down servers"));
}

/////////////////////////////////////////////////////////////////////////////
int Main::setValue(const ProcessParameter* p, const Session* session,
        const char* buf, size_t offset, size_t count)
{
    if (!(m_write or session->loggedIn()))
        return -EACCES;

    // Ask the implementation to change value.
    const char* data;
    const struct timespec* time;
    int rv = setValue(p, buf, offset, count, &data, &time);
    if (rv)
        return rv;

    msrproto->parameterChanged(p, offset, count, data, time);

    PersistentMap::iterator it = persistentMap.find(p);
    bool persistent = it != persistentMap.end();
    bool log = parameterLog.isEnabledFor(log4cplus::INFO_LOG_LEVEL);
    std::string logString;

    // Setup logString when parameter has to be logged
    if ((persistent and persistentLogTraceOn) or log) {
        std::ostringstream os;
        os.imbue(std::locale::classic());
        os << p->path;

        os << " = ";

        static_cast<const ProcessParameter*>(p)->print(os, 0, p->memSize);

        logString = os.str();
    }

    // Save persistent parameter
    if (persistent) {
        PdServ::Database(persistentLog,
                persistentConfig["database"].toString())
            .save(p, data, time);

        if (persistentLogTraceOn)
            LOG4CPLUS_INFO_STR(persistentLogTrace,
                    LOG4CPLUS_STRING_TO_TSTRING(logString));

        if (it->second) {
            LOG4CPLUS_WARN(persistentLog,
                    LOG4CPLUS_TEXT("Persistent parameter ")
                    << LOG4CPLUS_STRING_TO_TSTRING(p->path)
                    << LOG4CPLUS_TEXT(" is coupled to signal ")
                    << LOG4CPLUS_STRING_TO_TSTRING(it->second->path)
                    << LOG4CPLUS_TEXT(
                        ". Manually setting a parameter-signal pair "
                        "saves the parameter only and removes coupling. "
                        "Restart process soon."));
            it->second = 0;
        }
    }

    // Log parameter change
    if (log) {
        parameterLog.forcedLog(log4cplus::INFO_LOG_LEVEL,
                LOG4CPLUS_STRING_TO_TSTRING(logString));
    }

    return 0;
}

/////////////////////////////////////////////////////////////////////////////
unsigned int Main::setupPersistent()
{
    std::set<std::string> keys;

    persistentConfig = config("persistent");
    if (!persistentConfig)
        return 0;

    // Get variable list
    PdServ::Config varList(persistentConfig["variables"]);
    if (!varList[size_t(0)]) {
        LOG4CPLUS_INFO_STR(persistentLog,
                LOG4CPLUS_TEXT("Persistent variable list is empty"));
        return 0;
    }

    persistentLog = log4cplus::Logger::getRoot();
    persistentLogTraceOn = persistentConfig["trace"].toUInt();
    if (persistentLogTraceOn)
        persistentLogTrace =
            log4cplus::Logger::getInstance(LOG4CPLUS_TEXT("persistent"));

    const std::string databasePath(persistentConfig["database"].toString());
    if (databasePath.empty()) {
        LOG4CPLUS_WARN_STR(persistentLog,
                LOG4CPLUS_TEXT("No persistent database path specified"));
        return 0;
    }

    Database dataBase(persistentLog, databasePath);

    // Copy signals from tasks
    typedef std::map<std::string, const Signal*> SignalMap;
    SignalMap signalMap;

    typedef std::list<const Task*> TaskList;
    TaskList task = getTasks();
    for (TaskList::iterator it = task.begin();
            it != task.end(); ++it) {
        typedef std::list<const PdServ::Signal*> SignalList;

        SignalList signals =
            static_cast<const PdServ::Task*>(*it)->getSignals();

        for (SignalList::iterator it = signals.begin();
                it != signals.end(); ++it)
            signalMap[(*it)->path] = *it;
    }


    // Go through the variables section of the configuration to
    // find parameters to watch. There are 2 ways of specifying a variable
    // 1) string only pointing to a parameter to watch
    // 2) map with "parameter:" string pointing to a parameter to watch
    // 2) map with "parameter" and "signal" of a pair to watch
    // e.g.
    // variables:
    //     - "/path/to/parameter"
    //     - parameter: "/path/to/parameter"
    //     - parameter: /path/to/integrator/offset
    //       signal: "/path/to/integrator"
    for (size_t i = 0; varList[i]; ++i) {
        const PdServ::Config& item = varList[i];
        Parameter* param;
        const Signal* signal = 0;

        std::string path =
            (item.isMapping() ? item["parameter"] : item).toString();

        param = findParameter(path);
        if (!param) {
            // Parameter does not exist
            LOG4CPLUS_WARN(persistentLog,
                    LOG4CPLUS_TEXT("Persistent parameter ")
                    << LOG4CPLUS_STRING_TO_TSTRING(path)
                    << LOG4CPLUS_TEXT(" does not exist."));
            continue;
        }

        if (persistentMap.find(param) != persistentMap.end()) {
            LOG4CPLUS_INFO(persistentLog,
                    LOG4CPLUS_TEXT("Persistent parameter ")
                    << LOG4CPLUS_STRING_TO_TSTRING(path)
                    << LOG4CPLUS_TEXT(" traced already."));
            continue;
        }

        if (item.isMapping() and item["signal"]) {
            path = item["signal"].toString();

            if (!path.empty()) {
                // Parameter <-> Signal pair
                SignalMap::const_iterator srcIt(signalMap.find(path));

                if (srcIt == signalMap.end()) {
                    // Signal does not exist
                    LOG4CPLUS_WARN(persistentLog,
                            LOG4CPLUS_TEXT("Signal ")
                            << LOG4CPLUS_STRING_TO_TSTRING(path)
                            << LOG4CPLUS_TEXT(
                                " of persistent pair does not exist."));
                    continue;
                }
                signal = srcIt->second;
            }
        }

        if (signal) {
            // Check whether signal is compatable to parameter
            if (signal->dtype != param->dtype) {
                // Data types do not match
                LOG4CPLUS_WARN(persistentLog,
                        LOG4CPLUS_TEXT("Data type of signal ")
                        << LOG4CPLUS_STRING_TO_TSTRING(signal->path)
                        << LOG4CPLUS_TEXT(" and parameter ")
                        << LOG4CPLUS_STRING_TO_TSTRING(param->path)
                        << LOG4CPLUS_TEXT(" does not match"));
                continue;
            }
            else if (signal->dim != param->dim) {
                // Data dimensions do not match
                LOG4CPLUS_WARN(persistentLog,
                        LOG4CPLUS_TEXT("Data dimension of signal ")
                        << LOG4CPLUS_STRING_TO_TSTRING(signal->path)
                        << LOG4CPLUS_TEXT(" and parameter ")
                        << LOG4CPLUS_STRING_TO_TSTRING(param->path)
                        << LOG4CPLUS_TEXT(" does not match"));
                continue;
            }
        }

        persistentMap[param] = signal;
        keys.insert(param->path);
        if (signal)
            LOG4CPLUS_DEBUG(persistentLog,
                    LOG4CPLUS_TEXT("Added persistent parameter-signal pair: ")
                    << LOG4CPLUS_STRING_TO_TSTRING(signal->path)
                    << LOG4CPLUS_TEXT(" -> ")
                    << LOG4CPLUS_STRING_TO_TSTRING(param->path));
        else
            LOG4CPLUS_DEBUG(persistentLog,
                    LOG4CPLUS_TEXT("Added persistent parameter: ")
                    << LOG4CPLUS_STRING_TO_TSTRING(param->path));

        // Last but not least, read peristent value from database and
        // set parameter
        const struct timespec* mtime;
        const char* value;
        if (dataBase.read(param, &value, &mtime)) {
            initializeParameter(param, value, mtime, signal);
            if (persistentLogTraceOn) {
                std::ostringstream os;
                os.imbue(std::locale::classic());
                os << param->path;

                os << " = ";

                param->dtype.print(os, value, value, value + param->memSize);

                LOG4CPLUS_INFO_STR(persistentLogTrace,
                        LOG4CPLUS_STRING_TO_TSTRING(os.str()));
            }
        }
        else if (signal)
            initializeParameter(param, 0, 0, signal);
    }

    // Purge unneeded parameters from database, unless disabled by
    // configuration
    if (persistentConfig["cleanup"].toUInt(1))
        dataBase.checkKeys(keys);

    return persistentConfig["interval"].toUInt();
}

/////////////////////////////////////////////////////////////////////////////
void Main::savePersistent()
{
    if (persistentMap.empty())
        return;

    LOG4CPLUS_INFO_STR(persistentLog,
            LOG4CPLUS_TEXT("Saving persistent parameters"));

    // Open database and return if there are problems
    PdServ::Database db(persistentLog,
            persistentConfig["database"].toString());
    if (!db)
        return;

    // Only save signal/parameter pairs. Persistent paremters are saved as
    // they are changed
    for (PersistentMap::iterator it = persistentMap.begin();
            it != persistentMap.end(); ++it) {
        const Signal* signal = it->second;
        if (!signal)
            continue;

        const Parameter* param = it->first;
        char buf[param->memSize];
        struct timespec time;

        log_debug("Save %s", signal->path.c_str());
        if (getPersistentSignalValue(signal, buf, &time)) {
            db.save(param, buf, &time);

            if (persistentLogTraceOn) {
                std::ostringstream os;
                os.imbue(std::locale::classic());
                os << param->path;

                os << " = ";

                param->dtype.print(os, buf, buf, buf + param->memSize);

                LOG4CPLUS_INFO_STR(persistentLogTrace,
                        LOG4CPLUS_STRING_TO_TSTRING(os.str()));
            }

            LOG4CPLUS_DEBUG(persistentLog,
                    LOG4CPLUS_TEXT("Saved persistent parameter ")
                    << LOG4CPLUS_STRING_TO_TSTRING(param->path)
                    << LOG4CPLUS_TEXT(" from signal ")
                    << LOG4CPLUS_STRING_TO_TSTRING(signal->path));
        }
    }
}

/////////////////////////////////////////////////////////////////////////////
void Main::newEvent(const Event* event,
        size_t index, int i_state, const struct timespec* time)
{
    pthread::WriteLock lock(eventMutex);

    bool state = i_state >= 0;
    EventInstanceVector*& vec = eventMap[event];
    if (!vec)
        vec = new EventInstanceVector(event->nelem);

    EventInstance*& instance = vec->at(index);

    if (!state and !instance)
        return;

    Event::Priority priority = state
        ? static_cast<Event::Priority>(i_state)
        : instance->priority;

    // Check whether instance has been outcast from eventInstance and
    // lives in separate memory
    if (instance
            and (instance < &eventInstance.front()
                or instance > &eventInstance.back())) {
        danglingInstances.erase(instance);
        delete instance;
    }

    // Make sure that the event in history list has been reset.
    // Otherwise separate it out and make it dangling
    if (eventPtr->event and eventPtr->state) {
        EventInstance*& instPtrRef =
            eventMap[eventPtr->event]->at(eventPtr->index);
        if (instPtrRef == eventPtr) {
            instPtrRef = new EventInstance;
            *instPtrRef = *eventPtr;
            danglingInstances.insert(instPtrRef);
        }
    }

    // Let instance point to new event
    instance = state ? eventPtr : 0;

    eventPtr->event = event;
    eventPtr->index = index;
    eventPtr->priority = priority;
    eventPtr->seqNo = eventSeqNo++;
    eventPtr->time = *time;
    eventPtr->state = state;

    if (eventPtr++ == &eventInstance.back())
        eventPtr = &eventInstance.front();

    log4cplus::LogLevel log_prio;
    switch (priority) {
        case PdServ::Event::Emergency:
        case PdServ::Event::Alert:
        case PdServ::Event::Critical:
            log_prio = log4cplus::FATAL_LOG_LEVEL;
            break;
        case PdServ::Event::Error:
            log_prio = log4cplus::ERROR_LOG_LEVEL;
            break;
        case PdServ::Event::Warning:
            log_prio = log4cplus::WARN_LOG_LEVEL;
            break;
        case PdServ::Event::Notice:
        case PdServ::Event::Info:
            log_prio = log4cplus::INFO_LOG_LEVEL;
            break;
        case PdServ::Event::Debug:
        default:
            log_prio = log4cplus::DEBUG_LOG_LEVEL;
            break;
    }

    log4cplus::tostringstream os;

    os << time->tv_sec << '.'
        << std::setw(6) << std::setfill('0') << time->tv_nsec/1000
        << std::setw(0)
        << LOG4CPLUS_TEXT(": ");

    if (!state) {
        log_prio = log4cplus::INFO_LOG_LEVEL;
        os << LOG4CPLUS_TEXT("RESET ");
    }

    os << '/' << LOG4CPLUS_STRING_TO_TSTRING(event->path);
    if (event->nelem > 1)
        os << '[' << index << ']';
    os << '/' << '/';

    if (state and event->message and event->message[index])
        os << ' '
            << LOG4CPLUS_C_STR_TO_TSTRING(gettext(event->message[index]));

    eventLog.log(log_prio, os.str());
}

/////////////////////////////////////////////////////////////////////////////
const Main::EventInstance* Main::m_getEventInstance(uint32_t seqNo) const
{
    size_t ptr = size_t(seqNo) - eventInstance.front().seqNo;
    size_t len = eventInstance.size();

    if (ptr >= len)
        ptr += len;

    return ptr < len ? &eventInstance[ptr] : 0;
}

/////////////////////////////////////////////////////////////////////////////
void Main::getActiveEvents(std::list<EventData>* list) const
{
    pthread::ReadLock lock(eventMutex);

    // A set of sorted instances
    typedef std::set<const EventInstance*, EventInstance> EventDataSet;
    EventDataSet set;

    for (EventInstanceMap::const_iterator it = eventMap.begin();
            it != eventMap.end(); ++it) {
        const EventInstanceVector* vec = it->second;
        for (EventInstanceVector::const_iterator it2 = vec->begin();
                it2 != vec->end(); ++it2) {
            const EventInstance* instance = *it2;

            if (instance and instance->state)
                set.insert(instance);
        }
    }

    // Add last event as well
    const EventInstance* last = m_getEventInstance(eventSeqNo-1);
    if (last)
        set.insert(last);

    for (EventDataSet::iterator it = set.begin(); it != set.end(); ++it)
        list->push_back(**it);
}

/////////////////////////////////////////////////////////////////////////////
EventData Main::getEvent(uint32_t seqNo) const
{
    pthread::ReadLock lock(eventMutex);
    static EventData nullEvent;

    const EventInstance* e = m_getEventInstance(seqNo);

    return e and e->event and e->seqNo == seqNo ? *e : nullEvent;
}

/////////////////////////////////////////////////////////////////////////////
uint32_t Main::getCurrentEventId() const
{
    pthread::ReadLock lock(eventMutex);
    return eventSeqNo;
}

/////////////////////////////////////////////////////////////////////////////
void Main::prepare(Session* /*session*/) const
{
}

/////////////////////////////////////////////////////////////////////////////
void Main::cleanup(const Session* /*session*/) const
{
}

/////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////////
#ifdef GNUTLS_FOUND
/////////////////////////////////////////////////////////////////////////////
int Main::setupTLS(Config tlsConf, log4cplus::Logger& logger)
{
    int result;
    verifyClient = false;

    if (!tlsConf)
        return 0;

    LOG4CPLUS_INFO_STR(logger,
            LOG4CPLUS_TEXT("Starting TLS configuration"));


    // GnuTLS logging facility
    int logLevel = tlsConf["loglevel"].toUInt();
    if (logLevel > 0) {
        gnutls_global_set_log_level(logLevel);
        gnutls_global_set_log_function([](int /*prio*/, const char *err) {
            tlsLogger.forcedLog(
                    log4cplus::INFO_LOG_LEVEL, LOG4CPLUS_C_STR_TO_TSTRING(err));
        });
        ::tlsLogger = logger;
    }

    result = gnutls_global_init();
    if (result) {
        LOG4CPLUS_FATAL(logger,
                LOG4CPLUS_TEXT("gnutls_global_init() failed: ")
                << LOG4CPLUS_C_STR_TO_TSTRING(gnutls_strerror(result))
                << LOG4CPLUS_TEXT(" (")
                << LOG4CPLUS_C_STR_TO_TSTRING(
                    gnutls_strerror_name(result))
                << LOG4CPLUS_TEXT(")"));
        return result;
    }

    gnutls_dh_params_t p = nullptr;
    result = gnutls_dh_params_init(&p);  // Allocate memory
    if (result) {
        LOG4CPLUS_FATAL(logger,
                LOG4CPLUS_TEXT("gnutls_dh_params_init() failed: ")
                << LOG4CPLUS_C_STR_TO_TSTRING(gnutls_strerror(result))
                << LOG4CPLUS_TEXT(" (")
                << LOG4CPLUS_C_STR_TO_TSTRING(
                    gnutls_strerror_name(result))
                << LOG4CPLUS_TEXT(")"));
        return result;
    }
    dh_params.reset(p);

    Config dh(tlsConf["dh"]);
    if (dh) {
        FILE* fd = fopen(dh.toString().c_str(), "r");
        struct stat sb;

        if (!fd or fstat(fileno(fd), &sb)) {
            const char* func = fd ? "fstat" : "fdopen";
            LOG4CPLUS_WARN(logger,
                    LOG4CPLUS_C_STR_TO_TSTRING(func)
                    << LOG4CPLUS_TEXT("(")
                    << LOG4CPLUS_STRING_TO_TSTRING(dh.toString())
                    << LOG4CPLUS_TEXT(") failed: ")
                    << LOG4CPLUS_C_STR_TO_TSTRING(strerror(errno))
                    << LOG4CPLUS_TEXT(" (")
                    << errno
                    << LOG4CPLUS_TEXT(")"));
            sb.st_size = 0;
        }
        else {
            unsigned char buf[sb.st_size];
            gnutls_datum_t params;
            params.size = fread(buf, 1, sb.st_size, fd);
            params.data = buf;

            result = gnutls_dh_params_import_pkcs3(
                    dh_params.get(), &params, GNUTLS_X509_FMT_PEM);

            if (result) {
                LOG4CPLUS_FATAL(logger,
                        LOG4CPLUS_TEXT("gnutls_dh_params_import_pkcs3(")
                        << LOG4CPLUS_STRING_TO_TSTRING(dh.toString())
                        << LOG4CPLUS_TEXT(") failed: ")
                        << LOG4CPLUS_C_STR_TO_TSTRING(gnutls_strerror(result))
                        << LOG4CPLUS_TEXT(" (")
                        << LOG4CPLUS_C_STR_TO_TSTRING(
                            gnutls_strerror_name(result))
                        << LOG4CPLUS_TEXT(")"));
                return result;
            }
            else {
                LOG4CPLUS_INFO_STR(logger,
                        LOG4CPLUS_TEXT(
                            "Successfully loaded DH parameters from file"));
            }
        }

        if (fd)
            fclose(fd);
    }
    else {
        unsigned int bits(tlsConf["dh-bits"].toUInt(1024));
        result = gnutls_dh_params_generate2(dh_params.get(), bits);
        if (result) {
            LOG4CPLUS_FATAL(logger,
                    LOG4CPLUS_TEXT("gnutls_dh_params_generate2(")
                    << bits
                    << LOG4CPLUS_TEXT(") failed: ")
                    << LOG4CPLUS_C_STR_TO_TSTRING(gnutls_strerror(result))
                    << LOG4CPLUS_TEXT(" (")
                    << LOG4CPLUS_C_STR_TO_TSTRING(
                        gnutls_strerror_name(result))
                    << LOG4CPLUS_TEXT(")"));
            return result;
        }
        else {
            LOG4CPLUS_INFO(logger,
                    LOG4CPLUS_TEXT(
                        "Successfully generated DH parameters with ")
                    << bits
                    << LOG4CPLUS_TEXT(" bits"));
        }
    }

    // Set priority string
    std::string priority(tlsConf["priority"].toString("NORMAL"));
    const char* errpos = 0;
    gnutls_priority_t prio = nullptr;
    result = gnutls_priority_init(&prio, priority.c_str(), &errpos);
    if (result) {
        LOG4CPLUS_FATAL(logger,
                LOG4CPLUS_TEXT("gnutls_priority_init(")
                << LOG4CPLUS_STRING_TO_TSTRING(priority)
                << LOG4CPLUS_TEXT(") failed at position ")
                << (errpos - priority.c_str())
                << LOG4CPLUS_TEXT(": ")
                << LOG4CPLUS_C_STR_TO_TSTRING(gnutls_strerror(result))
                << LOG4CPLUS_TEXT(" (")
                << LOG4CPLUS_C_STR_TO_TSTRING(
                    gnutls_strerror_name(result))
                << LOG4CPLUS_TEXT(")"));
        return result;
    }
    else {
        LOG4CPLUS_INFO_STR(logger,
                LOG4CPLUS_TEXT("Successfully initialized priority string"));
        priority_cache.reset(prio);
    }

    gnutls_certificate_credentials_t cc = nullptr;
    result = gnutls_certificate_allocate_credentials(&cc);
    if (result) {
        LOG4CPLUS_FATAL(logger,
                LOG4CPLUS_TEXT(
                    "gnutls_certificate_allocate_credentials() failed: ")
                << LOG4CPLUS_C_STR_TO_TSTRING(gnutls_strerror(result))
                << LOG4CPLUS_TEXT(" (")
                << LOG4CPLUS_C_STR_TO_TSTRING(
                    gnutls_strerror_name(result))
                << LOG4CPLUS_TEXT(")"));
        return result;
    }
    tls.reset(cc);

    gnutls_certificate_set_dh_params(tls.get(), dh_params.get());

    std::string cert(tlsConf["cert"].toString());
    std::string key(tlsConf["key"].toString());
    result = gnutls_certificate_set_x509_key_file(
            tls.get(), cert.c_str(), key.c_str(), GNUTLS_X509_FMT_PEM);
    if (result) {
        LOG4CPLUS_FATAL(logger,
                LOG4CPLUS_TEXT("gnutls_certificate_set_x509_key_file(")
                << LOG4CPLUS_TEXT("key=")
                << LOG4CPLUS_STRING_TO_TSTRING(key)
                << LOG4CPLUS_TEXT(", cert=")
                << LOG4CPLUS_STRING_TO_TSTRING(cert)
                << LOG4CPLUS_TEXT(") failed: ")
                << LOG4CPLUS_C_STR_TO_TSTRING(gnutls_strerror(result))
                << LOG4CPLUS_TEXT(" (")
                << LOG4CPLUS_C_STR_TO_TSTRING(
                    gnutls_strerror_name(result))
                << LOG4CPLUS_TEXT(")"));
        tls.reset();
        return result;
    }
    else {
        LOG4CPLUS_INFO_STR(logger,
                LOG4CPLUS_TEXT(
                    "Successfully loaded server key and certificate"));
    }

    parseCertConfigItem(logger, tlsConf["ca"],  &Main::loadTrustFile);
    parseCertConfigItem(logger, tlsConf["crl"], &Main::loadCrlFile);

    return 0;
}

/////////////////////////////////////////////////////////////////////////////
void Main::destroyTLS()
{
    gnutls_global_deinit();
}

/////////////////////////////////////////////////////////////////////////////
void Main::loadTrustFile(log4cplus::Logger& logger, const char* cafile)
{
    int result = gnutls_certificate_set_x509_trust_file(
            tls.get(), cafile, GNUTLS_X509_FMT_PEM);
    if (result > 0) {
        LOG4CPLUS_INFO(logger,
                LOG4CPLUS_TEXT("Successfully loaded ")
                << result
                << LOG4CPLUS_TEXT(" certificates from ")
                << LOG4CPLUS_C_STR_TO_TSTRING(cafile));
    }
    else if (result == 0) {
        LOG4CPLUS_WARN(logger,
                LOG4CPLUS_TEXT("gnutls_certificate_set_x509_trust_file(): ")
                << LOG4CPLUS_STRING_TO_TSTRING(cafile)
                << LOG4CPLUS_TEXT(" contains no certificate authorities."));
        throw PdServ::Errno(EINVAL);
    }
    else {
        LOG4CPLUS_WARN(logger,
                LOG4CPLUS_TEXT("gnutls_certificate_set_x509_trust_file(")
                << LOG4CPLUS_STRING_TO_TSTRING(cafile)
                << LOG4CPLUS_TEXT(") failed: ")
                << LOG4CPLUS_C_STR_TO_TSTRING(gnutls_strerror(result))
                << LOG4CPLUS_TEXT(" (")
                << LOG4CPLUS_C_STR_TO_TSTRING(
                    gnutls_strerror_name(result))
                << LOG4CPLUS_TEXT(")"));
        throw PdServ::Errno(result);
    }
}

/////////////////////////////////////////////////////////////////////////////
void Main::loadCrlFile(log4cplus::Logger& logger, const char* crlfile)
{
    struct stat sb;

    LOG4CPLUS_DEBUG(logger,
            LOG4CPLUS_TEXT("Considering ")
            << LOG4CPLUS_C_STR_TO_TSTRING(crlfile)
            << LOG4CPLUS_TEXT(" as CRL file"));

    if (stat(crlfile, &sb) or !S_ISREG(sb.st_mode) or sb.st_size == 0) {
        const char* name = ::basename(crlfile);
        if (name) {
            datum_string str(name);

            blacklist.insert(str);
            LOG4CPLUS_INFO(logger,
                    LOG4CPLUS_TEXT("Added Key ID ")
                    << LOG4CPLUS_STRING_TO_TSTRING(std::string(str))
                    << LOG4CPLUS_TEXT(" to blacklist"));
        }
    }
    else {
        int result = gnutls_certificate_set_x509_crl_file(
                tls.get(), crlfile, GNUTLS_X509_FMT_PEM);
        if (result > 0) {
            LOG4CPLUS_INFO(logger,
                    LOG4CPLUS_TEXT("Successfully loaded ")
                    << result
                    << LOG4CPLUS_TEXT(" revoked certificates from ")
                    << LOG4CPLUS_C_STR_TO_TSTRING(crlfile));
        }
        else if (result == 0) {
            LOG4CPLUS_WARN(logger,
                    LOG4CPLUS_TEXT("gnutls_certificate_set_x509_crl_file(): ")
                    << LOG4CPLUS_STRING_TO_TSTRING(crlfile)
                    << LOG4CPLUS_TEXT(" contains no CRL."));
            throw PdServ::Errno(EINVAL);
        }
        else {
            LOG4CPLUS_WARN(logger,
                    LOG4CPLUS_TEXT("gnutls_certificate_set_x509_crl_file(")
                    << LOG4CPLUS_STRING_TO_TSTRING(crlfile)
                    << LOG4CPLUS_TEXT(") failed: ")
                    << LOG4CPLUS_C_STR_TO_TSTRING(gnutls_strerror(result))
                    << LOG4CPLUS_TEXT(" (")
                    << LOG4CPLUS_C_STR_TO_TSTRING(
                        gnutls_strerror_name(result))
                    << LOG4CPLUS_TEXT(")"));
            throw PdServ::Errno(result);
        }
    }
}

/////////////////////////////////////////////////////////////////////////////
void Main::parseCertConfigDir(log4cplus::Logger& logger, const char* path,
        void (Main::*loadFunc)(log4cplus::Logger&, const char*))
{
    DIR* dir = opendir(path);
    struct dirent* entry;

    if (dir)
        while ((entry = readdir(dir))) {
            if (entry->d_name[0] != '.') {
                std::string name(path);
                name.append(1,'/');
                name.append(entry->d_name);
                parseCertConfigDir(logger, name.c_str(), loadFunc);
            }
        }
    else
        (this->*loadFunc)(logger, path);
}

/////////////////////////////////////////////////////////////////////////////
void Main::parseCertConfigItem(log4cplus::Logger& logger, Config config,
        void (Main::*loadFunc)(log4cplus::Logger&, const char*))
{
    if (!config)
        return;

    verifyClient = true;
    gnutls_certificate_set_verify_function(
            tls.get(), Session::gnutls_verify_client);

    size_t i = 0;
    while (Config item = config[i++])
        parseCertConfigDir(logger, item.toString().c_str(), loadFunc);
}

/////////////////////////////////////////////////////////////////////////////
bool Main::tlsReady() const
{
    return static_cast<bool>(tls);
}

/////////////////////////////////////////////////////////////////////////////
void Main::initTlsSessionData(gnutls_session_t session) const
{
    gnutls_priority_set(session, priority_cache.get());
    gnutls_credentials_set(session, GNUTLS_CRD_CERTIFICATE, tls.get());
    if (verifyClient)
        gnutls_certificate_server_set_request(session, GNUTLS_CERT_REQUIRE);

    gnutls_db_set_retrieve_function(session, [](void *ptr, gnutls_datum_t key) {
        return reinterpret_cast<TlsSessionDB *>(ptr)->retrieve(key);
    });
    gnutls_db_set_remove_function(session, [](void *ptr, gnutls_datum_t key) {
        return reinterpret_cast<TlsSessionDB *>(ptr)->erase(key);
    });
    gnutls_db_set_store_function(
            session, [](void *ptr, gnutls_datum_t key, gnutls_datum_t data) {
                return reinterpret_cast<TlsSessionDB *>(ptr)->store(key, data);
            });
    gnutls_db_set_ptr(session, &tlsSessionDB);
}

/////////////////////////////////////////////////////////////////////////////

#endif

/////////////////////////////////////////////////////////////////////////////
void Main::setupAccessControl(const Config& config)
{
    const std::string guest = config["guest"].toString();

    m_loginMandatory = guest == "deny";
    m_write = guest.empty() or guest == "write";
}

/////////////////////////////////////////////////////////////////////////////
bool Main::loginMandatory() const
{
    return m_loginMandatory;
}
