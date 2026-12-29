#include "app/audio/SystemBus.h"

#include <cstdint>
#include <dlfcn.h>
#include <sys/resource.h>

namespace rig::app::audio
{
namespace
{
// The small part of libdbus-1 used here. The library is on every Linux desktop, so it is opened at run time and
// needs no development package. Its interface has been stable since version 1.0 (2006).
struct DBusConnection;
struct DBusMessage;
struct DBusError
{
    const char* name = nullptr;
    const char* message = nullptr;
    unsigned flags = 0;
    void* padding = nullptr;
};
constexpr int sessionBus = 0;
constexpr int systemBus = 1;
constexpr int typeEnd = 0;
constexpr int typeBool = 'b';
constexpr int typeInt = 'i';
constexpr int typeUint = 'u';
constexpr int typeUint64 = 't';
constexpr int patience = 3000; // ms

struct Library
{
    void* handle = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
    bool ok = handle != nullptr;

    template <typename F> F* find(const char* name)
    {
        void* symbol = handle != nullptr ? dlsym(handle, name) : nullptr;
        ok = ok && symbol != nullptr;
        return reinterpret_cast<F*>(symbol); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): how dlsym works
    }

    using Connection = DBusConnection;
    using Message = DBusMessage;
    using Error = DBusError;
    int (*threadsInit)() = find<int()>("dbus_threads_init_default");
    void (*errorInit)(Error*) = find<void(Error*)>("dbus_error_init");
    void (*errorFree)(Error*) = find<void(Error*)>("dbus_error_free");
    Connection* (*open)(int, Error*) = find<Connection*(int, Error*)>("dbus_bus_get_private");
    void (*exitOnDisconnect)(Connection*,
                             unsigned) = find<void(Connection*, unsigned)>("dbus_connection_set_exit_on_disconnect");
    void (*close)(Connection*) = find<void(Connection*)>("dbus_connection_close");
    void (*unref)(Connection*) = find<void(Connection*)>("dbus_connection_unref");
    unsigned (*hasOwner)(Connection*, const char*,
                         Error*) = find<unsigned(Connection*, const char*, Error*)>("dbus_bus_name_has_owner");
    int (*requestName)(Connection*, const char*, unsigned,
                       Error*) = find<int(Connection*, const char*, unsigned, Error*)>("dbus_bus_request_name");
    int (*releaseName)(Connection*, const char*,
                       Error*) = find<int(Connection*, const char*, Error*)>("dbus_bus_release_name");
    unsigned (*dispatch)(Connection*, int) = find<unsigned(Connection*, int)>("dbus_connection_read_write_dispatch");
    Message* (*call)(const char*, const char*, const char*, const char*) =
        find<Message*(const char*, const char*, const char*, const char*)>("dbus_message_new_method_call");
    unsigned (*append)(Message*, int, ...) = find<unsigned(Message*, int, ...)>("dbus_message_append_args");
    unsigned (*read)(Message*, Error*, int, ...) = find<unsigned(Message*, Error*, int, ...)>("dbus_message_get_args");
    Message* (*send)(Connection*, Message*, int, Error*) =
        find<Message*(Connection*, Message*, int, Error*)>("dbus_connection_send_with_reply_and_block");
    void (*drop)(Message*) = find<void(Message*)>("dbus_message_unref");
};

Library& dbus()
{
    static Library library = []
    {
        Library opened;
        opened.ok = opened.ok && opened.threadsInit() != 0;
        return opened;
    }();
    return library;
}

/// Frees itself, so no path leaks the text of an error.
struct Failure
{
    DBusError error;
    Failure() { dbus().errorInit(&error); }
    ~Failure() { dbus().errorFree(&error); }
    Failure(const Failure&) = delete;
    Failure& operator=(const Failure&) = delete;
    Failure(Failure&&) = delete;
    Failure& operator=(Failure&&) = delete;
};

DBusConnection* connect(int bus)
{
    if (!dbus().ok)
    {
        return nullptr;
    }
    Failure failure;
    DBusConnection* connection = dbus().open(bus, &failure.error);
    if (connection != nullptr)
    {
        dbus().exitOnDisconnect(connection, 0);
    }
    return connection;
}

void disconnect(DBusConnection* connection)
{
    if (connection != nullptr)
    {
        dbus().close(connection);
        dbus().unref(connection);
    }
}

/// Sends, frees the message and returns the reply, or null.
DBusMessage* ask(DBusConnection* connection, DBusMessage* message)
{
    Failure failure;
    DBusMessage* reply = dbus().send(connection, message, patience, &failure.error);
    dbus().drop(message);
    return reply;
}
} // namespace

struct Reservation::Bus
{
    DBusConnection* connection = connect(sessionBus);
    Bus() = default;
    ~Bus() { disconnect(connection); }
    Bus(const Bus&) = delete;
    Bus& operator=(const Bus&) = delete;
    Bus(Bus&&) = delete;
    Bus& operator=(Bus&&) = delete;
};

Reservation::Reservation() = default;

Reservation::~Reservation()
{
    release();
}

bool Reservation::take(int card)
{
    release();
    answer(); // notices a connection that has died
    if (bus_ == nullptr)
    {
        bus_ = std::make_unique<Bus>();
    }
    if (bus_->connection == nullptr)
    {
        bus_.reset(); // try again next time
        return true;
    }
    const std::string device = "Audio" + std::to_string(card);
    const std::string name = "org.freedesktop.ReserveDevice1." + device;
    const std::string path = "/org/freedesktop/ReserveDevice1/" + device;
    Failure failure;
    if (dbus().hasOwner(bus_->connection, name.c_str(), &failure.error) != 0)
    {
        DBusMessage* request =
            dbus().call(name.c_str(), path.c_str(), "org.freedesktop.ReserveDevice1", "RequestRelease");
        const std::int32_t priority = 100;
        dbus().append(request, typeInt, &priority, typeEnd);
        DBusMessage* reply = ask(bus_->connection, request);
        std::uint32_t released = 0;
        if (reply != nullptr)
        {
            Failure unread;
            dbus().read(reply, &unread.error, typeBool, &released, typeEnd);
            dbus().drop(reply);
        }
        if (released == 0)
        {
            return false;
        }
    }
    Failure refused;
    constexpr unsigned replaceButDoNotQueue = 2U | 4U;
    const int result = dbus().requestName(bus_->connection, name.c_str(), replaceButDoNotQueue, &refused.error);
    if (result != 1 && result != 4) // owner now, or already
    {
        return false;
    }
    name_ = name;
    return true;
}

void Reservation::release()
{
    if (!name_.empty())
    {
        Failure failure;
        dbus().releaseName(bus_->connection, name_.c_str(), &failure.error);
        name_.clear();
    }
}

void Reservation::answer()
{
    if (bus_ != nullptr && dbus().dispatch(bus_->connection, 0) == 0)
    {
        name_.clear(); // the bus went away, and our claim with it
        bus_.reset();
    }
}

bool makeRealtime(int threadId)
{
    DBusConnection* connection = connect(systemBus);
    if (connection == nullptr)
    {
        return false;
    }
    DBusMessage* request = dbus().call("org.freedesktop.RealtimeKit1", "/org/freedesktop/RealtimeKit1",
                                       "org.freedesktop.RealtimeKit1", "MakeThreadRealtime");
    const auto thread = static_cast<std::uint64_t>(threadId);
    const std::uint32_t priority = 15; // RealtimeKit allows 20 at most
    dbus().append(request, typeUint64, &thread, typeUint, &priority, typeEnd);
    DBusMessage* reply = ask(connection, request);
    if (reply != nullptr)
    {
        dbus().drop(reply);
    }
    disconnect(connection);
    return reply != nullptr;
}

void allowRealtime()
{
    const rlimit limit{150000, 200000}; // microseconds without a pause
    setrlimit(RLIMIT_RTTIME, &limit);
}
} // namespace rig::app::audio
