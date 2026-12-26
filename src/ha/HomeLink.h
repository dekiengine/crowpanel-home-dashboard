#pragma once

// The panel's link to Home Assistant. It runs on its own thread (on the
// board, on the processor core that does not draw), so a slow network never
// holds a frame up: the panel leaves what it wants done and picks up what
// changed, and neither waits for the other.
//
// The same thread finds, signs in to and lists a Home Assistant while the panel
// is being set up (Ask).

#include "ha/Entity.h"
#include "ha/FindHome.h"
#include "ha/Forecast.h"
#include "ha/HomeSetup.h"
#include "ha/Lists.h"
#include "ha/MediaFolder.h"
#include "ha/Messages.h"
#include "ha/PhoneSignIn.h"
#include "ha/SignIn.h"
#include "net/WebSocket.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace Home
{

enum class LinkState : uint8_t
{
    // No server set up
    Off,
    // The first try, or the network is not there yet
    Connecting,
    Online,
    // No answer; it keeps trying
    Unreachable,
    // Home Assistant turned the token down; it waits for a new one
    BadToken,
};

// Something to be done for the setup page, which may take some seconds.
struct SetupJob
{
    enum class Kind : uint8_t
    {
        // Which Home Assistants are there?
        Find,
        // Sign in with `name` and `secret`, and list the home
        SignIn,
        // Go on with the code it wanted, in `secret`
        Code,
        // List the home with the key the panel has, in `secret`
        List,
        // Let a phone sign in, and list the home. It answers more than once:
        // with the page for the phone, when that is back, and at the end. It
        // ends with the next job, whatever that is.
        Phone,
        // Nothing but that
        EndPhone,
        // Name `entity` `name` in Home Assistant, with the key in `secret`
        Rename,
    };
    Kind kind = Kind::Find;
    // Comes back with the answer, which may be one nobody waits for any more
    int id = 0;
    std::string server{};
    std::string name{};
    std::string secret{};
    std::string entity{};
};

struct SetupAnswer
{
    int id = 0;
    std::vector<FoundHome> homes{};
    // For a phone: the page it is to open, while that is there
    std::string page{};
    // The phone is back, and the panel signing in
    bool phoneBack = false;
    // Signing in: the panel's key and what is in the home, or what is missing
    SignIn::Result signIn{};
    std::string list{};
    // Why there is no list
    std::string error{};
};

// What became of a call with a tag.
struct CallAnswer
{
    int tag = 0;
    bool done = false;
    // Why not, as Home Assistant names it: "add_default_code"...
    std::string why{};
};

class HomeLink
{
public:
    // What came since it was last asked.
    struct News
    {
        // Each entity that changed, as it is now
        std::map<std::string, Entity> entities;
        std::optional<EnergyDay> energy;
        std::optional<SetupAnswer> setup;
        std::optional<ServerTime> time{};
        std::vector<CallAnswer> answers{};
        // Of the lists asked for (Look), each time one changes
        std::vector<ListAnswer> lists{};
        // The weather to come (Watch), by the hour, by the day or both
        std::vector<ForecastNews> forecasts{};
        // What it was asked about its Media (Media)
        std::vector<MediaAnswer> media{};
        // What the panel left there to be kept (Keep), each time the link is
        // new; empty when that is nothing
        std::optional<std::string> note{};
        // Home Assistant would not do something asked of it, that had no tag
        bool refused = false;
        // The home may have other devices than before: the link is new, or
        // Home Assistant said that one came or changed
        bool devices = false;
    };

    ~HomeLink();

    void Start(const HomeSetup& setup);
    void Stop();
    // The same home, set up another way: the link stays up, and what the
    // devices say is asked for anew, so nothing of the old setup is told.
    // Another home, or no link yet, and it starts as with Start.
    void Change(const HomeSetup& setup);
    // The same, under a screen that stays: only what is new is told.
    void Refresh(const HomeSetup& setup);

    // Whether the device is in a network. Nothing is tried until it is.
    void SetNetwork(bool up) { m_Network = up; }

    // Has it done as soon as it can be. Dropped while not online, which is the
    // false: a light must not switch minutes later, when the link is back.
    bool Call(ServiceCall call);
    // Whether one was dropped since this was last asked.
    bool TakeDropped() { return m_Dropped.exchange(false); }

    LinkState State() const { return m_State; }

    // What is new, or nothing. Never waits: when the thread is just then
    // handing something over, it is there the next frame.
    std::optional<News> TakeNews();

    // The answer is in the news. One at a time: a new one takes the place of
    // one not begun.
    void Ask(SetupJob job);

    // A list to have in the news while it is wanted, and again as it changes;
    // nothing to stop. One at a time for each of kLooks.
    static constexpr size_t kLooks = 2;
    void Look(size_t which, std::optional<ListAsk> ask);

    // The weather to come, in the news while it is wanted and again as it
    // changes: the entity it is of, or nothing to stop.
    void Watch(std::optional<std::string> weather);

    // What is in a folder of its Media, or where a picture there is. The answer
    // is in the news, also when the link goes first. False while not online:
    // then none comes.
    bool Media(MediaAsk ask);

    // Keeps this in Home Assistant, in the place of what was there. Dropped
    // while not online: the next link starts with what is there (News::note).
    void Keep(std::string note);

private:
    using Clock = std::chrono::steady_clock;

    void Run();
    // Each turn of the thread: connect when it is time to, and read what came.
    void Tend();
    void Connect();
    void Read();
    void ReadMessage(const JsonView& message);
    void SetOnline();
    void SendCalls();
    // A list as it is wanted, and as it was asked for
    struct Looked
    {
        std::optional<ListAsk> want{};
        bool changed = false;
        // The thread's own, with the id it went out with
        std::optional<ListAsk> asked{};
        int id = 0;
    };
    // Asked anew when it changed or the link is new
    void SendLook(Looked& look);
    void StopLook(Looked& look);
    void ReadList(Looked& look, const JsonView& message, bool event);
    void SendWatch();
    void SendMedia();
    void SendNote();
    void AskEnergy();
    void ReadDay(const std::string& text);
    void Lost(LinkState state);
    // Asks for what the setup's devices say, and the time: on a new link, and
    // when the setup changed
    void Subscribe();
    void AskEntities();
    void AskTime();
    void TakeNext();
    SetupAnswer Do(const SetupJob& job);
    // Takes in the home that `key` opens
    void List(const SetupJob& job, const std::string& key, SetupAnswer& out);
    void BeginPhone(const SetupJob& job);
    void TendPhone();
    void Report(SetupAnswer answer);
    void Say(std::string_view text) { m_Socket.Send(text); }

    // The thread's own.
    HomeSetup m_Setup;
    WebSocket m_Socket;
    Entities m_Entities;
    // The calls with a tag still to be answered, by the id they went out with
    std::map<int, int> m_Tags;
    // The same for what was asked of Media: its serial
    std::map<int, int> m_MediaAsked;
    bool m_SignedIn = false;
    int m_NextId = 1;
    int m_EntitiesId = 0;
    int m_TimeId = 0;
    int m_RegistryId = 0;
    int m_NoteId = 0;
    int m_KeepId = 0;
    int m_DayId = 0;
    int m_HoursId = 0;
    int m_StepsId = 0;
    std::array<Looked, kLooks> m_Looks{};
    // The ids the weather by the hour and by the day went out with
    int m_HourlyId = 0;
    int m_DailyId = 0;
    // The server's clock, and when it said it: a calendar's events are from
    // now. The board's own may not be set.
    std::optional<ServerTime> m_ServerTime;
    Clock::time_point m_ServerAt{};
    std::string m_Hours;
    double m_DayStart = 0.0;
    int m_DayHour = 0;
    Clock::time_point m_TryAt{};
    Clock::time_point m_HeardAt{};
    // The first thing asked of it since it was last heard
    Clock::time_point m_AskedAt{};
    Clock::time_point m_EnergyAt{};
    bool m_Pinged = false;
    int m_Failures = 0;
    SignIn m_SignIn;
    PhoneSignIn m_Phone;
    SetupJob m_PhoneJob;

    // Shared.
    std::atomic<bool> m_Stop{ false };
    std::atomic<bool> m_Network{ false };
    std::atomic<bool> m_Dropped{ false };
    std::atomic<LinkState> m_State{ LinkState::Off };
    std::mutex m_Mutex;
    // Under m_Mutex
    std::vector<ServiceCall> m_Calls;
    std::vector<MediaAsk> m_Media;
    std::optional<std::string> m_Note;
    std::optional<SetupJob> m_Job;
    std::optional<std::string> m_Watch;
    bool m_WatchChanged = false;
    // The setup to go on with (Change)
    std::optional<HomeSetup> m_Next;
    // For a screen that knows nothing yet
    bool m_TellAll = false;
    News m_News;
    bool m_HasNews = false;

    std::thread m_Thread;
    // The home the thread was started for: the caller's own
    std::string m_Server;
    std::string m_Token;
};

}
