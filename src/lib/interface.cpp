/*****************************************************************************
 *
 *  Copyright 2010 Richard Hacker (lerichi at gmx dot net)
 *            2025 Florian Pose <fp@igh.de>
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
 ****************************************************************************/

#include "Main.h"
#include "Task.h"
#include "Signal.h"
#include "Event.h"
#include "Parameter.h"
#include "../DataType.h"
#include <pdserv.h>
#include <git_revision_hash.h>

typedef std::vector<PdServ::DataType*> CompoundVector;
CompoundVector compoundType;

const char* const pdserv_version_str =  QUOTE(PDSERV_VERSION_MAJOR)
    "." QUOTE(PDSERV_VERSION_MINOR)
    "." QUOTE(PDSERV_VERSION_PATCH);
const char* const pdserv_full_version = GIT_REV;

static const PdServ::DataType& getDataType(int dt);

/////////////////////////////////////////////////////////////////////////////
struct pdserv* pdserv_create( const char *name, const char *version,
        int (*gettime)(struct timespec*))
{
    return reinterpret_cast<struct pdserv*>(
            new Main(name, version, gettime));
}

/////////////////////////////////////////////////////////////////////////////
void pdserv_config_file( struct pdserv* pdserv, const char *name)
{
    reinterpret_cast<Main*>(pdserv)->setConfigFile(name);
}

/////////////////////////////////////////////////////////////////////////////
void pdserv_set_parameter_writelock_cb(struct pdserv* pdserv,
        void (*fn)(int, void*), void* priv_data)
{
    reinterpret_cast<Main*>(pdserv)->setParameterWriteLock(fn, priv_data);
}

/////////////////////////////////////////////////////////////////////////////
struct pdtask* pdserv_create_task(struct pdserv* pdserv, double tsample,
        const char *name)
{
    return reinterpret_cast<struct pdtask*>(
            reinterpret_cast<Main*>(pdserv)->addTask(tsample, name));
}

/////////////////////////////////////////////////////////////////////////////
void pdserv_set_signal_readlock_cb(struct pdtask* pdtask,
        void (*fn)(int, void*), void* priv_data)
{
    reinterpret_cast<Task*>(pdtask)->setSignalReadLock(fn, priv_data);
}

/////////////////////////////////////////////////////////////////////////////
int pdserv_create_compound( const char *name, size_t size)
{
    int dt = pd_datatype_end + compoundType.size();
    compoundType.push_back(new PdServ::DataType(name, size));
    return dt;
}

/////////////////////////////////////////////////////////////////////////////
void pdserv_compound_add_field(int compound, const char *name,
        int data_type, size_t offset, size_t ndims, const size_t *dim)
{
    compoundType[compound - pd_datatype_end]
        ->addField(name, getDataType(data_type), offset, ndims, dim);
}

/////////////////////////////////////////////////////////////////////////////
void pdserv_exit(struct pdserv* pdserv)
{
    for (CompoundVector::const_iterator it = compoundType.begin();
            it != compoundType.end(); ++it)
        delete *it;
    delete reinterpret_cast<Main*>(pdserv);
}

/////////////////////////////////////////////////////////////////////////////
void pdserv_update_statistics(struct pdtask* task,
        double exec_time, double cycle_time, unsigned int overrun)
{
    reinterpret_cast<Task*>(task)->updateStatistics(
            exec_time, cycle_time, overrun);
}

/////////////////////////////////////////////////////////////////////////////
void pdserv_update(struct pdtask* task, const struct timespec *t)
{
    reinterpret_cast<Task*>(task)->rt_update(t);
}

/////////////////////////////////////////////////////////////////////////////
static const PdServ::DataType& getExtendedDataType(int dt)
{
    int size = 0;
    switch (dt) {
        case pd_schar_T:     size = sizeof(signed char); break;         // 12
        case pd_char_T:      size = sizeof(char); break;                // 13
        case pd_uchar_T:     size = sizeof(unsigned char); break;       // 14
        case pd_short_T:     size = sizeof(short); break;               // 15
        case pd_ushort_T:    size = sizeof(unsigned short); break;      // 16
        case pd_int_T:       size = sizeof(int); break;                 // 17
        case pd_uint_T:      size = sizeof(unsigned int); break;        // 18
        case pd_long_T:      size = sizeof(long); break;                // 19
        case pd_ulong_T:     size = sizeof(unsigned long); break;       // 20
        case pd_longlong_T:  size = sizeof(long long); break;           // 21
        case pd_ulonglong_T: size = sizeof(unsigned long long); break;  // 22
        case pd_ssize_T:     size = sizeof(ssize_t); break;             // 23
        case pd_size_T:      size = sizeof(size_t); break;              // 24
    }

    int sign = 0;
    switch (dt) {
        case pd_uchar_T:
        case pd_ushort_T:
        case pd_uint_T:
        case pd_ulong_T:
        case pd_ulonglong_T:
        case pd_size_T:          sign = 1; break;
    }

    switch (size) {
        case 1: return sign
                ? PdServ::DataType::uint8 : PdServ::DataType::int8;
        case 2: return sign
                ? PdServ::DataType::uint16 : PdServ::DataType::int16;
        case 4: return sign
                ? PdServ::DataType::uint32 : PdServ::DataType::int32;
        case 8: return sign
                ? PdServ::DataType::uint64 : PdServ::DataType::int64;
        default:
            return *compoundType[dt - pd_datatype_end];
    }
}

/////////////////////////////////////////////////////////////////////////////
static const PdServ::DataType& getDataType(int dt)
{
    switch (dt) {
        case pd_boolean_T: return PdServ::DataType::boolean;
        case pd_uint8_T:   return PdServ::DataType::uint8;
        case pd_uint16_T:  return PdServ::DataType::uint16;
        case pd_uint32_T:  return PdServ::DataType::uint32;
        case pd_uint64_T:  return PdServ::DataType::uint64;
        case pd_sint8_T:   return PdServ::DataType::int8;
        case pd_sint16_T:  return PdServ::DataType::int16;
        case pd_sint32_T:  return PdServ::DataType::int32;
        case pd_sint64_T:  return PdServ::DataType::int64;
        case pd_double_T:  return PdServ::DataType::float64;
        case pd_single_T:  return PdServ::DataType::float32;
        default:
                           return getExtendedDataType(dt);
    }
}

/////////////////////////////////////////////////////////////////////////////
struct pdevent *pdserv_event(
        struct pdserv* pdserv, const char *path, size_t n)
{
    Main *main = reinterpret_cast<Main*>(pdserv);

    return reinterpret_cast<struct pdevent *>(
            main->addEvent(path, n));
}

/////////////////////////////////////////////////////////////////////////////
void pdserv_event_set_text(struct pdevent* event, const char * const *text)
{
    if (text)
        reinterpret_cast<Event*>(event)->setTexts(text);
}

/////////////////////////////////////////////////////////////////////////////
void pdserv_event_set(const struct pdevent *event,
        size_t element, int prio, const timespec *t)
{
    static const Event::Priority map[] = {
        Event::Reset,
        Event::Emergency,
        Event::Alert,
        Event::Critical,
        Event::Error,
        Event::Warning,
        Event::Notice,
        Event::Info,
        Event::Debug,
    };

    reinterpret_cast<const Event*>(event)->set(
            element, prio < 9 ? map[prio] : Event::Debug, t);
}

/////////////////////////////////////////////////////////////////////////////
void pdserv_event_reset(const struct pdevent *event,
        size_t element, const timespec *t)
{
    pdserv_event_set(event, element, RESET_EVENT, t);
}

/////////////////////////////////////////////////////////////////////////////
void pdserv_event_set_all(const struct pdevent *event,
         const unsigned int* prio, const timespec *t)
{
    size_t count = reinterpret_cast<const Event*>(event)->nelem();
    for (size_t i = 0; i < count; ++i)
        pdserv_event_set(event, i, *prio++, t);
}

/////////////////////////////////////////////////////////////////////////////
int pdserv_event_export(const struct pdserv* pdserv, const char *path)
{
    auto main {reinterpret_cast<const Main*>(pdserv)};

    return main->exportEvents(path);
}

/////////////////////////////////////////////////////////////////////////////
struct pdvariable *pdserv_signal(
        struct pdtask* pdtask,
        unsigned int decimation,
        const char *path,
        int datatype,
        const void *addr,
        size_t n,
        const size_t *dim
        )
{
    Task *task = reinterpret_cast<Task*>(pdtask);

    Signal *s = task->addSignal(
            decimation, path, getDataType(datatype), addr, n, dim);

    return reinterpret_cast<struct pdvariable *>(
            static_cast<PdServ::Variable*>(s));
}

/////////////////////////////////////////////////////////////////////////////
void pdserv_signal_set_read_cb(
        struct pdvariable* var,
        read_signal_t read_cb,
        void* priv_data
        )
{
    Signal* s =
        static_cast<Signal*>(reinterpret_cast<PdServ::Variable*>(var));

    if (read_cb)
        s->read_cb = read_cb;
    s->priv_data = priv_data;
}

/////////////////////////////////////////////////////////////////////////////
struct pdvariable *pdserv_signal_cb(
        struct pdtask* pdtask,
        unsigned int decimation,
        const char *path,
        int datatype,
        const void *addr,
        size_t n,
        const size_t *dim,
        read_signal_t read_cb,
        void* priv_data
        )
{
    struct pdvariable* var =
        pdserv_signal(pdtask, decimation, path, datatype, addr, n, dim);
    pdserv_signal_set_read_cb(var, read_cb, priv_data);
    return var;
}

/////////////////////////////////////////////////////////////////////////////
struct pdvariable *pdserv_parameter(
        struct pdserv* pdserv,
        const char *path,
        unsigned int mode,
        int datatype,
        void *addr,
        size_t n,
        const size_t *dim,
        write_parameter_t trigger = 0,
        void *priv_data = 0
        )
{
    Main *main = reinterpret_cast<Main*>(pdserv);

    Parameter *p = main->addParameter(
            path, mode, getDataType(datatype), addr, n, dim);
    if (trigger)
        p->write_cb = trigger;
    p->priv_data = priv_data;

    return reinterpret_cast<struct pdvariable *>
        (static_cast<PdServ::Variable*>(p));
}

/////////////////////////////////////////////////////////////////////////////
void pdserv_set_alias(struct pdvariable *var, const char *alias)
{
    reinterpret_cast<PdServ::Variable*>(var)->alias = alias;
}

/////////////////////////////////////////////////////////////////////////////
void pdserv_set_unit(struct pdvariable *var, const char *unit)
{
    reinterpret_cast<PdServ::Variable*>(var)->unit = unit;
}

/////////////////////////////////////////////////////////////////////////////
void pdserv_set_comment(struct pdvariable *var, const char *comment)
{
    reinterpret_cast<PdServ::Variable*>(var)->comment = comment;
}

/////////////////////////////////////////////////////////////////////////////
int pdserv_prepare(struct pdserv* pdserv)
{
    return reinterpret_cast<Main*>(pdserv)->setup();
}

/////////////////////////////////////////////////////////////////////////////
const char *pdserv_get_variable_path(const struct pdvariable *var)
{
    return reinterpret_cast<const PdServ::Variable*>(var)->path.c_str();
}
