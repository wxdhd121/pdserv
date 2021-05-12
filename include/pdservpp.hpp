#pragma once

#include <memory>
#include <stdexcept>
#include <mutex>
#include <type_traits>

#include "pdserv.h"

namespace PdServ
{

#pragma once

#include <pdserv.h>

template <typename T>
struct DatatypeTraits
{
};

template <>
struct DatatypeTraits<double>
{
    static constexpr int identifier = pd_double_T;
};

template <>
struct DatatypeTraits<unsigned char>
{
    static constexpr int identifier = pd_uchar_T;
};

struct Variable
{
    struct create_failed : public std::runtime_error
    {
        create_failed() : std::runtime_error("Could not create pdvariable instance") {}
    };

    ::pdvariable *variable_;

    Variable(::pdvariable *variable) : variable_(variable)
    {
        if (!variable)
            throw create_failed();
    }

    void set_alias(const char *alias)
    {
        pdserv_set_alias(variable_, alias);
    }

    void set_unit(const char *unit)
    {
        pdserv_set_unit(variable_, unit);
    }

    void set_comment(const char *comment)
    {
        pdserv_set_comment(variable_, comment);
    }
};

struct Task
{
    ::pdtask *task_;

    struct create_failed : public std::runtime_error
    {
        create_failed() : std::runtime_error("Could not create pdtask instance") {}
    };

    Task(::pdtask *task) : task_(task)
    {
        if (!task)
            throw create_failed();
    }

    template <typename T>
    Variable signal(unsigned int decimation,
                    const char *path, T const *addr, size_t n, const size_t *dim = nullptr)
    {
        constexpr auto dtype = DatatypeTraits<T>::identifier;
        return {pdserv_signal(task_, decimation, path, dtype, addr, n, dim)};
    }

    void update(const timespec &t = {0, 0})
    {
        pdserv_update(task_, &t);
    }

    template <class T, void (T::*cb)(int)>
    void set_signal_writelock_cb(T *t)
    {
        pdserv_set_signal_readlock_cb(
            task_, +[](int lock, void *p)
                    {
                        T &obj = *reinterpret_cast<T *>(p);
                        (obj.*cb)(lock);
                    },
            t);
    }

    void set_signal_writelock(std::mutex &mut)
    {
        pdserv_set_signal_readlock_cb(
            task_, [](int lock, void *m)
            {
                std::mutex &mut(*reinterpret_cast<std::mutex *>(m));
                if (lock)
                    mut.lock();
                else
                    mut.unlock();
            },
            &mut);
    }

    void update_statistics(double exc_time, double cycle_time, unsigned int overrun)
    {
        pdserv_update_statistics(task_, exc_time, cycle_time, overrun);
    }
};

class ServBase
{
public:
    struct ServDeleter
    {
        void operator()(::pdserv *serv)
        {
            pdserv_exit(serv);
        }
    };
    std::unique_ptr<::pdserv, ServDeleter> instance_;

    struct create_failed : public std::runtime_error
    {
        create_failed() : std::runtime_error("Could not create pdserv instance") {}
    };

    struct prepare_failed : public std::runtime_error
    {
        prepare_failed() : std::runtime_error("Could not prepare pdserv") {}
    };

    ServBase() = default;
    ServBase(const char *name, const char *version, ::gettime_t gettime_cb) : instance_(pdserv_create(name, version, gettime_cb))
    {
        if (!instance_)
            throw create_failed();
    }
    ServBase(ServBase &&) = default;
    ServBase &operator=(ServBase &&) = default;

    void set_config_file_path(const char *file)
    {
        pdserv_config_file(instance_.get(), file);
    }

    void prepare()
    {
        if (pdserv_prepare(instance_.get()) != 0)
            throw prepare_failed();
    }

    Task create_task(double tsample, const char *name)
    {
        auto ans = pdserv_create_task(instance_.get(), tsample, name);
        return {ans};
    }

    void set_parameter_writelock(std::mutex &mut)
    {
        pdserv_set_parameter_writelock_cb(
            instance_.get(), [](int lock, void *m)
            {
                std::mutex &mut(*reinterpret_cast<std::mutex *>(m));
                if (lock)
                    mut.lock();
                else
                    mut.unlock();
            },
            &mut);
    }

    template <typename T, void (T::*fn)(int)>
    void set_parameter_writelock_cb(T *t)
    {
        pdserv_set_parameter_writelock_cb(
            instance_.get(), [](int lock, void *arg)
            { (reinterpret_cast<T *>(arg)->*fn)(lock); },
            t);
    }

    template <typename C, int (C::*cb)(const ::pdvariable *, void *, const void *, size_t, ::timespec *), typename T>
    Variable parameter(C *c, const char *path, unsigned int mode, T *addr, size_t n, const size_t *dim = nullptr)
    {
        constexpr auto dtype = DatatypeTraits<T>::identifier;
        pdvariable *const ans = pdserv_parameter(
            instance_.get(), path, mode, dtype, addr, n, dim,
            [](const struct pdvariable *param, void *dst, const void *src, size_t len, struct timespec *time, void *priv_data)
            {
                auto &obj = *reinterpret_cast<C *>(priv_data);
                (obj.*cb)(param, dst, src, len, time);
            },
            c);
        return {ans};
    }

    template <typename T>
    Variable parameter(const char *path, unsigned int mode, T *addr, size_t n, const size_t *dim = nullptr)
    {
        constexpr auto dtype = DatatypeTraits<T>::identifier;
        return {pdserv_parameter(instance_.get(), path, mode, dtype, addr, n, dim, nullptr, nullptr)};
    }

protected:
    ~ServBase() = default;
};

struct Server : public ServBase
{
};

class Compound
{
    int id_;

public:
    Compound(const char *name, size_t size)
        : id_(pdserv_create_compound(name, size)) {}

    int get_id() const { return id_; }

    void add_field(const char *name, int data_type, size_t offset, size_t ndims, const size_t *dim = nullptr)
    {
        pdserv_compound_add_field(id_, name, data_type, offset, ndims, dim);
    }
};

namespace detail
{
    template <int = 0>
    constexpr std::false_type is_pchar_array(...)
    {
        return {};
    }

    template <size_t N>
    constexpr std::true_type is_pchar_array(const char *const (&)[N])
    {
        return {};
    }

    template <size_t N>
    constexpr std::true_type is_pchar_array(const char *(&)[N])
    {
        return {};
    }
}

template <typename TextHolder>
class Event
{
    ::pdevent *event_ = nullptr;

    static_assert(decltype(detail::is_pchar_array(TextHolder::strings))::value,
                    "strings is not an array of const char*, could not compute size");

public:
    using TT = decltype(TextHolder::strings);

    enum Priority
    {
        Reset = RESET_EVENT,
        Emergency = EMERG_EVENT,
        Altert = ALERT_EVENT,
        Critical = CRIT_EVENT,
        Error = ERROR_EVENT,
        Warning = WARN_EVENT,
        Notice = NOTICE_EVENT,
        Info = INFO_EVENT,
        Debug = DEBUG_EVENT,
    };

    static constexpr const char *const *text = TextHolder::strings;
    static constexpr size_t size = sizeof(TextHolder::strings) / sizeof(void *);

    struct create_failed : public std::runtime_error
    {
        create_failed() : std::runtime_error("Could not create pdevent instance") {}
    };

    Event() = default;
    Event(ServBase const &serv, const char *path) : event_(pdserv_event(serv.instance_.get(), path, size))
    {
        if (!event_)
            throw create_failed();

        pdserv_event_set_text(event_, text);
    }

    void set(size_t element, Priority priority, ::timespec const &t)
    {
        if (element >= size - 1)
            return;

        pdserv_event_set(event_, element, priority, &t);
    }

    void set_all(Priority priority, ::timespec const &t)
    {
    }

    void reset(size_t element, ::timespec const &t)
    {
        if (element >= size - 1)
            return;

        pdserv_event_reset(event_, element, &t);
    }
};


}
