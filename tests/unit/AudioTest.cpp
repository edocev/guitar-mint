#include "app/SingleInstance.h"
#include "app/audio/Cards.h"
#include "app/audio/Session.h"
#include "app/audio/SoundServer.h"
#include "app/audio/Stream.h"
#include "engine/GuitarEngine.h"
#include "engine/MicEngine.h"

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

using namespace rig::app::audio;

TEST_CASE("USB interfaces come before built-in sound, and the remembered one before all")
{
    const std::vector<Card> cards{
        {0, "Laptop", "hw:0,0", false}, {1, "Blue", "hw:1,0", true}, {2, "Red", "hw:2,0", true}};
    CHECK(chooseCard(cards, "")->name == "Blue");
    CHECK(chooseCard(cards, "Red")->name == "Red");
    CHECK(chooseCard(cards, "Laptop")->name == "Laptop");
    CHECK(chooseCard(cards, "Unplugged") == nullptr); // never a surprise switch to another card
    CHECK(chooseCard({cards[0]}, "")->name == "Laptop");
    CHECK(chooseCard({}, "") == nullptr);
}

TEST_CASE("Looking for cards works on any computer, also with none")
{
    for (const Card& card : findCards())
    {
        CHECK_FALSE(card.name.empty());
        CHECK(card.pcm.starts_with("hw:"));
    }
}

TEST_CASE("The sound server's device list is understood")
{
    const auto devices =
        parseDevices("Sink #1\n\tState: SUSPENDED\n\tName: alsa_output.usb\n\tDescription: My card\n"
                     "\tChannel Map: a,b,c,d\n\tProperties:\n\t\talsa.card = \"12\"\n\t\tdevice.class = \"sound\"\n\n"
                     "Source #2\n\tName: alsa_output.usb.monitor\n\tDescription: Monitor of My card\n"
                     "Source #3\n\tName: bad\n\t\talsa.card = \"x99999999999\"\n");
    REQUIRE(devices.size() == 3);
    CHECK(devices[0] == ServerDevice{"alsa_output.usb", "My card", 12, false, 4, "a,b,c,d"});
    CHECK(devices[1].monitor);
    CHECK(devices[2].card == -1);
    CHECK(parseDevices("").empty());
    CHECK(parseInfo("Server Name: x\nDefault Sink: here\n", "Default Sink") == "here");
    CHECK(parseInfo("nothing", "Default Sink").empty());
}

TEST_CASE("Helper programs return their output, and failures and hangs return nothing")
{
    CHECK(runProgram({"echo", "one two; $HOME"}) == "one two; $HOME\n"); // no shell in between
    CHECK(runProgram({"false"}).empty());
    CHECK(runProgram({"no-such-program-here"}).empty());
    CHECK(runProgram({}).empty());
    const auto began = std::chrono::steady_clock::now();
    CHECK(runProgram({"sleep", "30"}).empty());
    CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(6));
}

TEST_CASE("A stream starts, plays and stops, again and again")
{
    rig::engine::GuitarEngine engine;
    engine.setMuted(false);
    Stream stream;
    for (int round = 0; round < 3; ++round)
    {
        REQUIRE(stream.start({"null", "null", 0, 48000, 128, false}, engine) == 0); // ALSA's pretend card
        CHECK(stream.format().rate == 48000);
        CHECK(stream.format().period == 128);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        CHECK(stream.running());
        CHECK_FALSE(engine.silent());
        stream.stop();
        CHECK_FALSE(stream.running());
        CHECK(stream.error() == 0);
        CHECK(engine.silent()); // it faded out first
    }
}

TEST_CASE("A missing card is an error, not a crash")
{
    rig::engine::GuitarEngine engine;
    Stream stream;
    CHECK(stream.start({"hw:31,0", "hw:31,0", 0, 48000, 128}, engine) < 0);
    CHECK_FALSE(stream.running());
    stream.stop();
}

TEST_CASE("The session waits for a card that is not plugged in, and quits quickly")
{
    rig::engine::GuitarEngine engine;
    const auto began = std::chrono::steady_clock::now();
    {
        rig::engine::MicEngine mic;
        Session session(engine, mic, "/nonexistent/rig-test");
        CHECK(session.status().state == State::off);
        session.wish({.mode = Mode::guitar, .card = "A card nobody has"});
        State state = State::off;
        for (int i = 0; i < 100 && state != State::noCard; ++i)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            state = session.status().state;
        }
        CHECK(state == State::noCard);
        CHECK(session.status().card.name == "A card nobody has");
        session.wish({});
        for (int i = 0; i < 100 && state != State::off; ++i)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            state = session.status().state;
        }
        CHECK(state == State::off);
    }
    CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(4));
}

namespace
{
/// A pretend sound server with a USB interface, laptop speakers and a screen, playing one song.
struct FakeServer
{
    std::string sink = "usb", song = "1";
    bool plugged = true, answering = true;
    int ignoredSwitches = 0;

    std::string operator()(const std::vector<std::string>& a)
    {
        if (!answering)
        {
            return {};
        }
        if (a[0] == "info")
        {
            return "Default Sink: " + sink + "\n";
        }
        if (a[0] == "set-default-sink")
        {
            if (ignoredSwitches > 0)
            {
                --ignoredSwitches;
            }
            else if (a[1] != "usb" || plugged)
            {
                sink = a[1];
            }
        }
        else if (a[0] == "move-sink-input")
        {
            CHECK(a[1] == "77");
            song = a[2] == "usb" ? "1" : "3";
        }
        else if (a.size() == 2)
        {
            return std::string(plugged ? "Name: usb\nalsa.card = \"1\"\n" : "") +
                   "Name: screen\nDescription: HDMI\nalsa.card = \"2\"\nName: laptop\nalsa.card = \"2\"\n";
        }
        else if (a[2] == "sinks")
        {
            return std::string(plugged ? "1\tusb\tx\n" : "") + "2\tscreen\tx\n3\tlaptop\tx\n";
        }
        else
        {
            return "77\t" + song + "\t9\tprotocol\n";
        }
        return {};
    }
};

struct Speakers
{
    std::filesystem::path file =
        std::filesystem::temp_directory_path() / ("rig-test-" + std::to_string(getpid())) / "speakers";
    FakeServer server;
    StandInSpeakers speakers = make();
    StandInSpeakers make()
    {
        return StandInSpeakers(file.string(), [this](const std::vector<std::string>& a) { return server(a); });
    }
    Speakers() = default;
    ~Speakers() { std::filesystem::remove_all(file.parent_path()); }
    Speakers(const Speakers&) = delete;
    Speakers& operator=(const Speakers&) = delete;
    Speakers(Speakers&&) = delete;
    Speakers& operator=(Speakers&&) = delete;
};
} // namespace

TEST_CASE("Other sound moves to the laptop speakers and back, together with what is playing")
{
    Speakers s;
    s.speakers.leave(1);
    CHECK(s.server.sink == "laptop"); // not the screen
    CHECK(s.server.song == "3");
    CHECK(std::filesystem::exists(s.file));
    s.speakers.comeBack();
    CHECK(s.server.sink == "usb");
    CHECK(s.server.song == "1");
    s.server.sink = "laptop"; // the server changes its mind once
    s.speakers.comeBack();
    CHECK(s.server.sink == "usb");
    CHECK_FALSE(std::filesystem::exists(s.file));
    s.speakers.comeBack();
    CHECK_FALSE(s.speakers.away());
}

TEST_CASE("Sound that plays elsewhere, or has nowhere to go, is left alone")
{
    Speakers s;
    s.speakers.leave(2);
    CHECK(s.server.sink == "usb");
    s.file = "/proc/no/such/place";
    StandInSpeakers unwritable = s.make();
    unwritable.leave(1);
    CHECK(s.server.sink == "usb");
    s.file = std::filesystem::temp_directory_path() / ("rig-test-" + std::to_string(getpid())) / "speakers";
}

TEST_CASE("Speakers chosen by hand meanwhile stay chosen")
{
    Speakers s;
    s.speakers.leave(1);
    s.server.sink = "screen";
    s.speakers.comeBack();
    CHECK(s.server.sink == "screen");
    CHECK_FALSE(s.speakers.away());
}

TEST_CASE("After unplugging, a crash or a silent server, the speakers still come back later")
{
    Speakers s;
    s.speakers.leave(1);
    s.server.plugged = false;
    s.speakers.comeBack();
    CHECK(s.server.sink == "laptop");
    s.server.answering = false;
    s.speakers.comeBack();
    CHECK(std::filesystem::exists(s.file)); // nothing is forgotten
    s.server.plugged = s.server.answering = true;
    s.server.ignoredSwitches = 2;
    StandInSpeakers nextStart = s.make();
    nextStart.repairOldCrash();
    CHECK(s.server.sink == "usb");
    nextStart.comeBack();
    CHECK_FALSE(std::filesystem::exists(s.file));
}

namespace
{
/// A pretend sound server that can also get an output of ours, with two programs playing.
struct Desk
{
    std::string sink = "usb", song = "usb", game = "laptop", modules = "1\tmodule-x\t\n", volume, mute;
    bool plugged = true, ours = false, works = true;

    [[nodiscard]] std::vector<std::string> sinks() const
    {
        std::vector<std::string> all{"laptop"};
        if (plugged)
        {
            all.emplace_back("usb");
        }
        if (ours)
        {
            all.emplace_back(MusicSink::name);
        }
        return all;
    }
    std::string operator()(const std::vector<std::string>& a)
    {
        const std::string what = a[0] + (a[0] == "list" ? " " + a.back() + (a.size() == 2 ? " long" : "") : "");
        std::string answer;
        if (what == "info")
        {
            return "Default Sink: " + sink + "\n";
        }
        if (what == "list sinks long")
        {
            for (const std::string& name : sinks())
            {
                answer += "\tName: " + name + "\n\tMute: " + (name == "usb" ? "yes" : "no") +
                          "\n\tVolume: front-left: 42588 /  65% / -11.23 dB,   front-right: 42588 /  65%\n" +
                          (name == "usb"      ? "alsa.card = \"1\"\n"
                           : name == "laptop" ? "alsa.card = \"2\"\n"
                                              : "");
            }
        }
        else if (what == "list sinks")
        {
            for (const std::string& name : sinks())
            {
                answer += name + "-id\t" + name + "\tx\n";
            }
        }
        else if (what == "list sink-inputs")
        {
            answer = "7\t" + song + "-id\tx\n8\t" + game + "-id\tx\n";
        }
        else if (what == "list modules")
        {
            answer = modules;
        }
        else if (what == "set-default-sink")
        {
            sink = a[1];
        }
        else if (what == "move-sink-input")
        {
            (a[1] == "7" ? song : game) = a[2];
        }
        else if (what == "set-sink-volume")
        {
            volume = a[2];
        }
        else if (what == "set-sink-mute")
        {
            mute = a[2];
        }
        else if (what == "load-module" && works)
        {
            ours = true;
            modules += "40\tmodule-null-sink\t" + a[2] + "\n";
            answer = "40\n";
        }
        else if (what == "unload-module")
        {
            CHECK(a[1] == "40");
            CHECK(sink != MusicSink::name); // or the server would have to guess
            ours = false;
            modules = "1\tmodule-x\t\n";
        }
        return answer;
    }
};

struct Music
{
    Speakers folder; // only for a place to write
    Desk desk;
    StandInSpeakers::Server ask = [this](const std::vector<std::string>& a) { return desk(a); };
    StandInSpeakers speakers{folder.file.string(), ask};
    MusicSink sink{folder.file.string() + "-music", ask};
    void begin()
    {
        REQUIRE(sink.open(1));
        speakers.gather(1, MusicSink::name);
    }
    void end()
    {
        speakers.leaveOurs(MusicSink::name);
        sink.close();
    }
};
} // namespace

TEST_CASE("While playing guitar, other programs play through us, as loud as before, and then go back")
{
    Music m;
    m.begin();
    CHECK(m.sink.cardSink() == "usb");
    CHECK(m.desk.sink == MusicSink::name);
    CHECK(m.desk.song == MusicSink::name);
    CHECK(m.desk.game == "laptop"); // was not on the card
    CHECK(m.desk.volume == "42588");
    CHECK(m.desk.mute == "1");
    m.end();
    CHECK(m.desk.sink == "usb");
    CHECK(m.desk.song == "usb");
    CHECK_FALSE(m.desk.ours);
    CHECK(std::filesystem::is_empty(m.folder.file.parent_path()));
}

TEST_CASE("Choosing the card we hold sends the sound to us, and other speakers stay chosen")
{
    Music m;
    m.begin();
    m.desk.sink = m.desk.song = "usb"; // picked in the desktop's sound menu
    m.speakers.gather(1, MusicSink::name);
    CHECK(m.desk.sink == MusicSink::name);
    CHECK(m.desk.song == MusicSink::name);
    m.desk.sink = m.desk.song = "laptop";
    m.speakers.gather(1, MusicSink::name);
    CHECK(m.desk.sink == "laptop");
    m.desk.song = "usb"; // only one program, as the server remembers it there
    m.speakers.gather(1, MusicSink::name);
    CHECK(m.desk.song == MusicSink::name);
    m.end();
    CHECK(m.desk.sink == "laptop");
    CHECK_FALSE(m.desk.ours);
}

TEST_CASE("Unplugging the card moves the music to the laptop, and plugging it in again brings it back")
{
    Music m;
    m.begin();
    m.desk.plugged = false;
    m.end();
    CHECK(m.desk.sink == "laptop");
    CHECK(m.desk.song == "laptop");
    CHECK_FALSE(m.desk.ours);
    m.desk.plugged = true;
    m.begin();
    CHECK(m.desk.sink == MusicSink::name);
    m.end();
    CHECK(m.desk.sink == "usb");
}

TEST_CASE("After a crash our output is cleared away, and without one of ours nothing is touched")
{
    Music m;
    m.begin();
    StandInSpeakers next(m.folder.file.string(), m.ask);
    MusicSink nextSink(m.folder.file.string() + "-music", m.ask);
    next.repairOldCrash();
    next.leaveOurs(MusicSink::name);
    nextSink.close();
    CHECK(m.desk.sink == "usb");
    CHECK_FALSE(m.desk.ours);
    m.desk.ours = true; // belongs to another copy of the app
    nextSink.close();
    CHECK(m.desk.ours);
    m.desk.ours = m.desk.works = false;
    CHECK_FALSE(nextSink.open(1));
}

TEST_CASE("The right mic is chosen for calls")
{
    const std::vector<Card> cards{{1, "Blue", "hw:1,0", true}, {2, "Laptop", "hw:2,0", false}};
    const std::vector<ServerDevice> sources{{"webcam", "Webcam", 0, false},
                                            {"blue.monitor", "x", 1, true},
                                            {"blue", "Blue", 1, false},
                                            {"laptop", "Laptop", 2, false},
                                            {"other_program", "x", -1, false}};
    CHECK(chooseMic(sources, cards, "")->name == "blue");
    CHECK(chooseMic(sources, cards, "Laptop")->name == "laptop");
    CHECK(chooseMic(sources, cards, "Unplugged") == nullptr);
    CHECK(chooseMic(sources, {cards[1]}, "")->name == "webcam");
    CHECK(chooseMic({sources[1], sources[4]}, cards, "") == nullptr); // never a loop through ourselves
}

namespace
{
struct FakeMics
{
    std::string source = "blue", modules = "1\tmodule-x\t\n";
    bool works = true, answering = true;
    std::string operator()(const std::vector<std::string>& a)
    {
        if (!answering)
        {
            return {};
        }
        if (a[0] == "info")
        {
            return "Default Source: " + source + "\n";
        }
        if (a[0] == "set-default-source")
        {
            source = a[1];
        }
        if (a[0] == "load-module" && works)
        {
            mkfifo(a[3].substr(5).c_str(), 0600);
            reader = open(a[3].substr(5).c_str(), O_RDONLY | O_NONBLOCK);
            modules += "31\tmodule-pipe-source\t" + a[2] + "\n";
            return "31\n";
        }
        if (a[0] == "unload-module")
        {
            CHECK(a[1] == "31");
            modules = "1\tmodule-x\t\n";
        }
        return a[0] == "list" ? modules : "";
    }
    int reader = -1;
};
} // namespace

TEST_CASE("The mic for calls appears, carries sound, and leaves everything as it was")
{
    const Speakers folder; // only for a place to write
    const std::string file = folder.file.string();
    std::filesystem::create_directories(folder.file.parent_path());
    FakeMics server;
    const auto ask = [&server](const std::vector<std::string>& a) { return server(a); };
    {
        VirtualMic mic(file, file + ".pipe", ask);
        REQUIRE(mic.open());
        CHECK(mic.open());
        CHECK(server.source == VirtualMic::name);
        mic.write(std::vector<float>{0.0f, 0.5f, -1.0f, 9.0f});
        std::array<std::int16_t, 8> heard{};
        CHECK(read(server.reader, heard.data(), sizeof(heard)) == 8);
        CHECK(heard[1] == 16384);
        CHECK(heard[2] == -32767);
        CHECK(heard[3] == 32767);
        mic.write(std::vector<float>(480000, 0.1f)); // nobody reads: must not wait
        close(server.reader);
        mic.write(std::vector<float>(480, 0.1f)); // the server is gone: must not end the program
    }
    CHECK(server.source == "blue");
    CHECK(server.modules.find("31") == std::string::npos);
    CHECK_FALSE(std::filesystem::exists(file));

    server.works = false;
    VirtualMic broken(file, file + ".pipe", ask);
    CHECK_FALSE(broken.open());
    CHECK(server.source == "blue");
}

TEST_CASE("After a crash the old mic becomes the default again")
{
    const Speakers folder;
    const std::string file = folder.file.string();
    std::filesystem::create_directories(folder.file.parent_path());
    std::ofstream(file) << "blue\n";
    FakeMics server;
    server.source = VirtualMic::name;
    server.modules += std::string("31\tmodule-pipe-source\tsource_name=") + VirtualMic::name + "\n";
    VirtualMic mic(file, file + ".pipe", [&server](const std::vector<std::string>& a) { return server(a); });
    mic.repairOldCrash();
    CHECK(server.source == "blue");
    CHECK(server.modules.find("31") == std::string::npos);
    CHECK_FALSE(std::filesystem::exists(file));
}

TEST_CASE("The mic for calls comes back after the sound server restarts, and still knows the original")
{
    const Speakers folder;
    const std::string file = folder.file.string();
    std::filesystem::create_directories(folder.file.parent_path());
    FakeMics server;
    {
        VirtualMic mic(file, file + ".pipe", [&server](const std::vector<std::string>& a) { return server(a); });
        REQUIRE(mic.open());
        close(server.reader);
        server.modules = "1\tmodule-x\t\n"; // restarted: our mic is gone and something else is the default
        server.source = "webcam";
        CHECK_FALSE(mic.lost());
        mic.write(std::vector<float>{0.5f});
        CHECK(mic.lost());
        REQUIRE(mic.open());
        CHECK_FALSE(mic.lost());
        CHECK(server.source == VirtualMic::name);
        CHECK(server.modules.find(VirtualMic::name) != std::string::npos);
        mic.write(std::vector<float>{0.5f});
        std::int16_t heard = 0;
        CHECK(read(server.reader, &heard, sizeof(heard)) == 2);
        close(server.reader);
    }
    CHECK(server.source == "blue");
}

TEST_CASE("It is known whether a call is listening")
{
    std::string outputs = "14\t9\t62\tmodule-x\tfloat32le\n";
    const auto server = [&outputs](const std::vector<std::string>& a) -> std::string
    { return a.back() == "sources" ? "9\tblue\tx\n15\tguitar_mint\tx\n" : outputs; };
    CHECK_FALSE(VirtualMic::inUse(server));
    outputs += "20\t15\t70\tmodule-x\ts16le\n";
    CHECK(VirtualMic::inUse(server));
    CHECK_FALSE(VirtualMic::inUse([](const auto&) { return std::string(); }));
}

TEST_CASE("A second start asks the first one to show itself")
{
    const std::string name = "rig-test-" + std::to_string(getpid());
    const std::string lock = (std::filesystem::temp_directory_path() / name).string();
    {
        const rig::app::SingleInstance one(name, lock);
        const rig::app::SingleInstance two(name, lock);
        CHECK(one.first());
        CHECK_FALSE(two.first());
        CHECK_FALSE(one.asked());
        two.askToShow();
        two.askToShow();
        CHECK(one.asked());
        CHECK_FALSE(one.asked());
        CHECK(rig::app::SingleInstance(name + "-other", lock + "-other").first());
    }
    CHECK(rig::app::SingleInstance(name, lock).first());            // free again
    const rig::app::SingleInstance squatter(name, lock + "-other"); // someone else took the name
    CHECK(rig::app::SingleInstance(name, lock).first());
    std::filesystem::remove(lock);
    std::filesystem::remove(lock + "-other");
}
