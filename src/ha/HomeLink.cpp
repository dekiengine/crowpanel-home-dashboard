#include "ha/HomeLink.h"

#include "ha/HomeRename.h"

#include "ha/HomeList.h"

#include <algorithm>
#include <array>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "esp_pthread.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

namespace Home
{

namespace
{
using namespace std::chrono_literals;

constexpr int kConnectTimeoutMs = 4000;
// Between looks at the network: quick enough for a switch to feel instant,
// and nearly nothing to do each time
constexpr auto kTurn = 10ms;
// Nothing heard for this long: ask whether it is still there
constexpr auto kQuiet = 15s;
// No answer to that either: the link is gone
constexpr auto kGone = 25s;
// The same while something asked of it is not answered: somebody stands there
// and waits for the light
constexpr auto kQuietAsked = 2s;
constexpr auto kGoneAsked = 6s;
constexpr auto kEnergyEvery = 5min;
// Seconds until the next try, after each failure in a row
constexpr std::array<int, 5> kRetrySeconds{ 1, 2, 4, 8, 15 };
}

HomeLink::~HomeLink()
{
    Stop();
}

void HomeLink::Start(const HomeSetup& setup)
{
    Stop();
    m_Setup = setup;
    m_Server = setup.server;
    m_Token = setup.token;
    m_Next.reset();
    m_State = setup.Configured() ? LinkState::Connecting : LinkState::Off;
    m_Failures = 0;
    m_TryAt = {};
    m_Stop = false;
#ifdef ESP_PLATFORM
    // On the core that does not draw, below what the display and the Wi-Fi
    // do there. Its stack is in the large external memory: the internal has
    // only a few KB to spare. A thread with its stack there must not write
    // to flash, so the panel saves the setup, not this thread.
    esp_pthread_cfg_t config = esp_pthread_get_default_config();
    config.pin_to_core = (xPortGetCoreID() + 1) % portNUM_PROCESSORS;
    config.prio = 2;
    config.thread_name = "home_link";
    config.stack_size = 12 * 1024;
    config.stack_alloc_caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    esp_pthread_set_cfg(&config);
#endif
    m_Thread = std::thread([this] { Run(); });
#ifdef ESP_PLATFORM
    config = esp_pthread_get_default_config();
    esp_pthread_set_cfg(&config);
#endif
}

void HomeLink::Stop()
{
    m_Stop = true;
    if (m_Thread.joinable())
    {
        m_Thread.join();
    }
}

void HomeLink::Change(const HomeSetup& setup)
{
    const bool same = m_Thread.joinable() && !m_Stop && setup.Configured() && setup.server == m_Server &&
                      setup.token == m_Token && m_State != LinkState::BadToken;
    if (!same)
    {
        Start(setup);
        return;
    }
    const std::lock_guard lock(m_Mutex);
    m_Next = setup;
    m_TellAll = true;
    // Nothing of what was asked or told for the setup before
    m_News = {};
    m_HasNews = false;
    m_Calls.clear();
    m_Job.reset();
    for (Looked& look : m_Looks)
    {
        look.want.reset();
        look.changed = true;
    }
    // Until its devices are here
    LinkState online = LinkState::Online;
    m_State.compare_exchange_strong(online, LinkState::Connecting);
}

void HomeLink::Refresh(const HomeSetup& setup)
{
    const std::lock_guard lock(m_Mutex);
    m_Next = setup;
}

void HomeLink::TakeNext()
{
    std::vector<std::string> before;
    bool tellAll = false;
    {
        const std::lock_guard lock(m_Mutex);
        if (!m_Next)
        {
            return;
        }
        before = m_Setup.Entities();
        m_Setup = std::move(*m_Next);
        m_Next.reset();
        tellAll = std::exchange(m_TellAll, false);
    }
    // Not yet let in: it asks once it is
    if (!m_SignedIn || !m_Socket.IsOpen())
    {
        return;
    }
    if (tellAll)
    {
        if (m_TimeId != 0)
        {
            Say(UnsubscribeMessage(m_NextId++, m_TimeId));
        }
        for (Looked& look : m_Looks)
        {
            StopLook(look);
        }
        m_DayId = m_HoursId = m_StepsId = 0;
        m_EnergyAt = {};
        m_Tags.clear();
        AskTime();
    }
    // The same devices still say what changes; a new screen knows none yet
    if (tellAll || before != m_Setup.Entities())
    {
        if (m_EntitiesId != 0)
        {
            Say(UnsubscribeMessage(m_NextId++, m_EntitiesId));
        }
        m_Entities.clear();
        AskEntities();
    }
}

void HomeLink::Subscribe()
{
    AskEntities();
    AskTime();
}

void HomeLink::AskEntities()
{
    const std::vector<std::string> wanted = m_Setup.Entities();
    m_EntitiesId = 0;
    // An empty list would ask for every entity in the house
    if (wanted.empty())
    {
        SetOnline();
        return;
    }
    // Online once the devices are here: let in, but with a network too weak
    // for what they all say, it would show a home that does not answer
    m_EntitiesId = m_NextId++;
    Say(SubscribeMessage(m_EntitiesId, wanted));
}

void HomeLink::AskTime()
{
    m_TimeId = m_NextId++;
    Say(TemplateMessage(m_TimeId, kTimeTemplate));
}

bool HomeLink::Call(ServiceCall call)
{
    // Under it, as in Lost: one that comes just as the link goes would be kept
    // for the next
    const std::lock_guard lock(m_Mutex);
    if (m_State != LinkState::Online)
    {
        m_Dropped = true;
        return false;
    }
    m_Calls.push_back(std::move(call));
    return true;
}

std::optional<HomeLink::News> HomeLink::TakeNews()
{
    const std::unique_lock lock(m_Mutex, std::try_to_lock);
    if (!lock || !m_HasNews)
    {
        return std::nullopt;
    }
    m_HasNews = false;
    return std::exchange(m_News, {});
}

void HomeLink::Ask(SetupJob job)
{
    const std::lock_guard lock(m_Mutex);
    m_Job = std::move(job);
}

SetupAnswer HomeLink::Do(const SetupJob& job)
{
    SetupAnswer out{ .id = job.id };
    std::string key;
    switch (job.kind)
    {
    case SetupJob::Kind::Find: out.homes = FindHomes(m_Stop); return out;
    case SetupJob::Kind::SignIn: out.signIn = m_SignIn.Start(job.server, job.name, job.secret, m_Stop); break;
    case SetupJob::Kind::Code: out.signIn = m_SignIn.Code(job.secret, m_Stop); break;
    case SetupJob::Kind::List: key = job.secret; break;
    case SetupJob::Kind::Rename:
        out.error = RenameInHome(job.server, job.secret, job.entity, job.name, m_Stop);
        return out;
    // Not done in one go: BeginPhone
    case SetupJob::Kind::Phone:
    case SetupJob::Kind::EndPhone: return out;
    }
    List(job, key.empty() ? out.signIn.token : key, out);
    return out;
}

void HomeLink::List(const SetupJob& job, const std::string& key, SetupAnswer& out)
{
    if (!key.empty())
    {
        FetchedList list = FetchHome(job.server, key, m_Stop);
        out.list = std::move(list.text);
        out.error = std::move(list.error);
    }
}

void HomeLink::Report(SetupAnswer answer)
{
    const std::lock_guard lock(m_Mutex);
    m_News.setup = std::move(answer);
    m_HasNews = true;
}

void HomeLink::BeginPhone(const SetupJob& job)
{
    m_PhoneJob = job;
    SetupAnswer answer{ .id = job.id };
    if (m_Phone.Open(job.server))
    {
        answer.page = m_Phone.Page();
    }
    else
    {
        answer.signIn.error = m_Phone.Why();
    }
    Report(std::move(answer));
}

void HomeLink::TendPhone()
{
    if (const std::optional<std::string> code = m_Phone.Tend())
    {
        const std::string client = m_Phone.Page();
        m_Phone.Close();
        Report({ .id = m_PhoneJob.id, .phoneBack = true });
        SetupAnswer answer{ .id = m_PhoneJob.id };
        answer.signIn = m_SignIn.FromPage(m_PhoneJob.server, client, *code, m_Stop);
        List(m_PhoneJob, answer.signIn.token, answer);
        Report(std::move(answer));
    }
    else if (m_Phone.IsOver())
    {
        m_Phone.Close();
        SetupAnswer answer{ .id = m_PhoneJob.id };
        answer.signIn.error = "No phone signed in. Tap your home to try again.";
        Report(std::move(answer));
    }
}

void HomeLink::Run()
{
    while (!m_Stop)
    {
        if (m_Network)
        {
            Tend();
            std::optional<SetupJob> job;
            {
                const std::lock_guard lock(m_Mutex);
                job = std::exchange(m_Job, std::nullopt);
            }
            if (job)
            {
                m_Phone.Close();
                if (job->kind == SetupJob::Kind::Phone)
                {
                    BeginPhone(*job);
                }
                else if (job->kind != SetupJob::Kind::EndPhone)
                {
                    Report(Do(*job));
                }
            }
            if (m_Phone.IsOpen())
            {
                TendPhone();
            }
        }
        else if (m_Socket.IsOpen())
        {
            Lost(LinkState::Unreachable);
        }
        std::this_thread::sleep_for(kTurn);
    }
    m_Phone.Close();
    m_Socket.Close();
}

void HomeLink::Tend()
{
    if (!m_Setup.Configured() || m_State == LinkState::BadToken)
    {
        return;
    }
    TakeNext();
    const Clock::time_point now = Clock::now();
    if (!m_Socket.IsOpen())
    {
        if (now >= m_TryAt)
        {
            Connect();
        }
        return;
    }
    Read();
    if (m_State == LinkState::BadToken)
    {
        return;
    }
    if (!m_Socket.IsOpen())
    {
        Lost(LinkState::Unreachable);
        return;
    }
    if (m_Socket.TakeHeard())
    {
        m_HeardAt = now;
        m_Pinged = false;
    }
    else if (const bool asked = m_AskedAt > m_HeardAt; now - (asked ? m_AskedAt : m_HeardAt) > (asked ? kGoneAsked : kGone))
    {
        // Whoever asked last is told that it did not happen
        m_Dropped = m_Dropped || asked;
        Lost(LinkState::Unreachable);
        return;
    }
    else if (now - (asked ? m_AskedAt : m_HeardAt) > (asked ? kQuietAsked : kQuiet) && !m_Pinged)
    {
        m_Pinged = true;
        m_Socket.Ping();
    }
    if (m_SignedIn)
    {
        SendCalls();
        for (Looked& look : m_Looks)
        {
            SendLook(look);
        }
        SendWatch();
        SendMedia();
        SendNote();
        if (now >= m_EnergyAt)
        {
            m_EnergyAt = now + kEnergyEvery;
            AskEnergy();
        }
    }
}

void HomeLink::Connect()
{
    std::string why;
    const std::optional<ServerAddress> server = ReadAddress(m_Setup.server, why);
    if (!server || !m_Socket.Open(server->host, server->port, "/api/websocket", kConnectTimeoutMs, server->secure))
    {
        Lost(LinkState::Unreachable);
        return;
    }
    m_SignedIn = false;
    m_Pinged = false;
    m_HeardAt = Clock::now();
}

void HomeLink::Lost(LinkState state)
{
    m_Socket.Close();
    m_SignedIn = false;
    const int wait = kRetrySeconds[std::min<size_t>(static_cast<size_t>(m_Failures), kRetrySeconds.size() - 1)];
    ++m_Failures;
    m_TryAt = Clock::now() + std::chrono::seconds(wait);
    const std::lock_guard lock(m_Mutex);
    m_State = state;
    m_Dropped = m_Dropped || !m_Calls.empty();
    m_Calls.clear();
    m_Note.reset();
    for (const auto& [id, serial] : std::exchange(m_MediaAsked, {}))
    {
        m_News.media.push_back({ .serial = serial, .lost = true });
    }
    for (const MediaAsk& ask : std::exchange(m_Media, {}))
    {
        m_News.media.push_back({ .serial = ask.serial, .lost = true });
    }
    m_HasNews = m_HasNews || !m_News.media.empty();
}

void HomeLink::SetOnline()
{
    m_State = LinkState::Online;
    m_Failures = 0;
}

void HomeLink::Look(size_t which, std::optional<ListAsk> ask)
{
    const std::lock_guard lock(m_Mutex);
    Looked& look = m_Looks[which];
    if (ask != look.want)
    {
        look.want = std::move(ask);
        look.changed = true;
    }
}

void HomeLink::StopLook(Looked& look)
{
    if (look.id != 0 && look.asked && Subscribes(look.asked->kind))
    {
        Say(UnsubscribeMessage(m_NextId++, look.id));
    }
    look.id = 0;
    look.asked.reset();
}

void HomeLink::SendLook(Looked& look)
{
    std::optional<ListAsk> ask;
    {
        const std::lock_guard lock(m_Mutex);
        if (!look.changed)
        {
            return;
        }
        look.changed = false;
        ask = look.want;
    }
    StopLook(look);
    look.asked = std::move(ask);
    if (!look.asked)
    {
        return;
    }
    if (look.asked->kind == ListKind::Events)
    {
        using namespace std::chrono;
        const int64_t now =
            m_ServerTime ? m_ServerTime->now + duration_cast<seconds>(Clock::now() - m_ServerAt).count()
                         : duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
        // What is on now, and the next four weeks
        look.asked->from = IsoTime(now - 60);
        look.asked->to = IsoTime(now + 28 * 24 * 3600);
    }
    look.id = m_NextId++;
    Say(ListMessage(look.id, *look.asked));
}

void HomeLink::ReadList(Looked& look, const JsonView& message, bool event)
{
    ListAnswer answer{ .serial = look.asked->serial };
    if (event)
    {
        const JsonView body = message["event"];
        answer.items = look.asked->kind == ListKind::Events ? ReadEvents(body) : ReadItems(body);
    }
    else if (!message["success"].Bool())
    {
        answer.failed = true;
        look.id = 0;
    }
    else if (look.asked->kind == ListKind::Music)
    {
        answer.items = ReadMusic(message["result"], answer.title);
        look.id = 0;
    }
    else
    {
        // A subscription begun: its events have the list
        return;
    }
    const std::lock_guard lock(m_Mutex);
    m_News.lists.push_back(std::move(answer));
    m_HasNews = true;
}

void HomeLink::Watch(std::optional<std::string> weather)
{
    const std::lock_guard lock(m_Mutex);
    if (weather != m_Watch)
    {
        m_Watch = std::move(weather);
        m_WatchChanged = true;
    }
}

void HomeLink::SendWatch()
{
    std::optional<std::string> weather;
    {
        const std::lock_guard lock(m_Mutex);
        if (!std::exchange(m_WatchChanged, false))
        {
            return;
        }
        weather = m_Watch;
    }
    for (int* id : { &m_HourlyId, &m_DailyId })
    {
        if (const int old = std::exchange(*id, 0); old != 0)
        {
            Say(UnsubscribeMessage(m_NextId++, old));
        }
        if (weather)
        {
            *id = m_NextId++;
            Say(ForecastMessage(*id, *weather, id == &m_DailyId));
        }
    }
}

bool HomeLink::Media(MediaAsk ask)
{
    if (m_State != LinkState::Online)
    {
        return false;
    }
    const std::lock_guard lock(m_Mutex);
    m_Media.push_back(std::move(ask));
    return true;
}

void HomeLink::SendMedia()
{
    std::vector<MediaAsk> asks;
    {
        const std::lock_guard lock(m_Mutex);
        asks.swap(m_Media);
    }
    for (const MediaAsk& ask : asks)
    {
        m_MediaAsked[m_NextId] = ask.serial;
        Say(MediaMessage(m_NextId++, ask));
    }
}

void HomeLink::Keep(std::string note)
{
    if (m_State != LinkState::Online)
    {
        return;
    }
    const std::lock_guard lock(m_Mutex);
    m_Note = std::move(note);
}

void HomeLink::SendNote()
{
    std::optional<std::string> note;
    {
        const std::lock_guard lock(m_Mutex);
        note.swap(m_Note);
    }
    if (note)
    {
        m_KeepId = m_NextId++;
        Say(WriteNoteMessage(m_KeepId, *note));
    }
}

void HomeLink::SendCalls()
{
    std::vector<ServiceCall> calls;
    {
        const std::lock_guard lock(m_Mutex);
        calls.swap(m_Calls);
    }
    if (!calls.empty() && m_AskedAt <= m_HeardAt)
    {
        m_AskedAt = Clock::now();
        m_Pinged = false;
    }
    for (const ServiceCall& call : calls)
    {
        if (call.tag != 0)
        {
            m_Tags[m_NextId] = call.tag;
        }
        Say(CallMessage(m_NextId++, call));
    }
}

void HomeLink::Read()
{
    while (std::optional<std::string> text = m_Socket.Receive())
    {
        const JsonView message = JsonView::Parse(*text);
        // Several in one when a lot changes at once
        if (message.IsArray())
        {
            message.ForEachItem([this](const JsonView& one) { ReadMessage(one); });
        }
        else
        {
            ReadMessage(message);
        }
        if (m_State == LinkState::BadToken)
        {
            return;
        }
    }
}

void HomeLink::ReadMessage(const JsonView& message)
{
    const std::string type = message["type"].Text();
    if (type == "auth_required")
    {
        Say(AuthMessage(m_Setup.token));
        return;
    }
    if (type == "auth_invalid")
    {
        // Not tried again: Home Assistant can shut a device out that keeps
        // knocking with a wrong token.
        Lost(LinkState::BadToken);
        return;
    }
    if (type == "auth_ok")
    {
        m_SignedIn = true;
        m_NextId = 1;
        m_DayId = m_HoursId = m_StepsId = 0;
        m_EnergyAt = {};
        m_Entities.clear();
        m_Tags.clear();
        // Asked again on the new link
        for (Looked& look : m_Looks)
        {
            look.id = 0;
            look.asked.reset();
        }
        m_HourlyId = m_DailyId = 0;
        {
            const std::lock_guard lock(m_Mutex);
            for (Looked& look : m_Looks)
            {
                look.changed = look.want.has_value();
            }
            m_WatchChanged = m_Watch.has_value();
        }
        Subscribe();
        // Three ids in a row: a device, what it is part of, or an area changed
        m_RegistryId = m_NextId;
        m_NextId += 3;
        Say(EventsMessage(m_RegistryId, "entity_registry_updated"));
        Say(EventsMessage(m_RegistryId + 1, "device_registry_updated"));
        Say(EventsMessage(m_RegistryId + 2, "area_registry_updated"));
        m_NoteId = m_NextId++;
        Say(ReadNoteMessage(m_NoteId));
        {
            const std::lock_guard lock(m_Mutex);
            m_News.devices = true;
            m_HasNews = true;
        }
        return;
    }

    const int id = static_cast<int>(message["id"].Number().value_or(0.0));
    if (type == "event" && m_RegistryId != 0 && id >= m_RegistryId && id < m_RegistryId + 3)
    {
        const std::lock_guard lock(m_Mutex);
        m_News.devices = true;
        m_HasNews = true;
        return;
    }
    if (type == "event" && id == m_EntitiesId)
    {
        const std::vector<std::string> touched = ApplyEvent(message["event"], m_Entities);
        const std::lock_guard lock(m_Mutex);
        for (const std::string& name : touched)
        {
            m_News.entities[name] = m_Entities[name];
        }
        m_HasNews = m_HasNews || !touched.empty();
        SetOnline();
        return;
    }
    if (id != 0 && (id == m_HourlyId || id == m_DailyId) && (type == "event" || type == "result"))
    {
        const bool daily = id == m_DailyId;
        const bool none = type == "result" && !message["success"].Bool();
        // A subscription begun says nothing yet: its events do
        if (type == "event" || none)
        {
            ForecastNews news =
                none ? ForecastNews{ .daily = daily, .none = true } : ReadForecast(message["event"], daily);
            if (none)
            {
                (daily ? m_DailyId : m_HourlyId) = 0;
            }
            const std::lock_guard lock(m_Mutex);
            m_News.forecasts.push_back(std::move(news));
            m_HasNews = true;
        }
        return;
    }
    const auto look = std::ranges::find_if(m_Looks, [id](const Looked& one) { return one.id == id && one.asked; });
    if (id != 0 && look != m_Looks.end() && (type == "event" || type == "result"))
    {
        ReadList(*look, message, type == "event");
        return;
    }
    if (type == "event" && id == m_TimeId)
    {
        if (const std::optional<ServerTime> time = ReadServerTime(message["event"]["result"].Text()))
        {
            m_ServerTime = time;
            m_ServerAt = Clock::now();
            const std::lock_guard lock(m_Mutex);
            m_News.time = time;
            m_HasNews = true;
        }
        return;
    }
    if (type == "event" && id == m_DayId)
    {
        Say(UnsubscribeMessage(m_NextId++, m_DayId));
        m_DayId = 0;
        ReadDay(message["event"]["result"].Text());
        return;
    }
    if (type != "result")
    {
        return;
    }
    const bool done = message["success"].Bool();
    if (const auto asked = m_MediaAsked.find(id); asked != m_MediaAsked.end())
    {
        MediaAnswer answer = done ? ReadMedia(message["result"]) : MediaAnswer{ .refused = true };
        answer.serial = asked->second;
        m_MediaAsked.erase(asked);
        const std::lock_guard lock(m_Mutex);
        m_News.media.push_back(std::move(answer));
        m_HasNews = true;
        return;
    }
    if (id == m_NoteId)
    {
        if (done)
        {
            const std::lock_guard lock(m_Mutex);
            m_News.note = message["result"]["value"].Text();
            m_HasNews = true;
        }
        return;
    }
    if (id == m_KeepId)
    {
        // Not kept there, it is still on the panel
        return;
    }
    if (id == m_TimeId)
    {
        // Without it there is no clock, and the rest goes on
        return;
    }
    if (id == m_HoursId)
    {
        m_HoursId = 0;
        m_Hours = done ? std::string(message["result"].Raw()) : std::string();
    }
    else if (id == m_StepsId)
    {
        m_StepsId = 0;
        if (done)
        {
            const EnergyDay day =
                ReadEnergy(m_Setup, JsonView::Parse(m_Hours), message["result"], m_DayStart, m_DayHour);
            const std::lock_guard lock(m_Mutex);
            m_News.energy = day;
            m_HasNews = true;
        }
        m_Hours = {};
    }
    else if (const auto tag = m_Tags.find(id); tag != m_Tags.end())
    {
        const std::lock_guard lock(m_Mutex);
        m_News.answers.push_back(
            { .tag = tag->second, .done = done, .why = message["error"]["translation_key"].Text() });
        m_HasNews = true;
        m_Tags.erase(tag);
    }
    else if (!done && m_RegistryId != 0 && id >= m_RegistryId && id < m_RegistryId + 3)
    {
        // It will not say when the home changes: the panel still looks each
        // time the link is new. Nobody asked for this, so nobody is told
    }
    else if (!done)
    {
        if (id == m_EntitiesId)
        {
            // There will be no devices, and the rest goes on
            SetOnline();
        }
        const std::lock_guard lock(m_Mutex);
        m_News.refused = true;
        m_HasNews = true;
    }
}

// The day by the hour takes three steps: when the day began where the house
// is, then its hours, then the minutes since the last whole one.
void HomeLink::AskEnergy()
{
    if (m_Setup.grid.empty() && m_Setup.solar.empty())
    {
        return;
    }
    m_DayId = m_NextId++;
    Say(TemplateMessage(m_DayId, kDayTemplate));
}

void HomeLink::ReadDay(const std::string& text)
{
    // "deki <start of the day> <start of the hour> <hour>"
    const size_t day = text.find(' ');
    const size_t hour = day == std::string::npos ? day : text.find(' ', day + 1);
    const size_t number = hour == std::string::npos ? hour : text.find(' ', hour + 1);
    if (number == std::string::npos)
    {
        return;
    }
    const std::string dayStart = text.substr(day + 1, hour - day - 1);
    const std::string hourStart = text.substr(hour + 1, number - hour - 1);
    const std::optional<double> start = ReadTime(dayStart);
    const std::optional<double> hourAt = ReadTime(hourStart);
    if (!start || !hourAt)
    {
        return;
    }
    m_DayStart = *start * 1000.0;
    m_DayHour = static_cast<int>((*hourAt - *start) / 3600.0);
    std::vector<std::string> meters;
    for (const std::string* meter : { &m_Setup.grid, &m_Setup.solar, &m_Setup.returned })
    {
        meters.append_range(MetersOf(*meter));
    }
    m_HoursId = m_NextId++;
    Say(StatisticsMessage(m_HoursId, meters, dayStart, "hour"));
    // The whole day in small steps too: the last hour is counted some
    // minutes after it ends, and ReadEnergy takes only what the hours lack.
    m_StepsId = m_NextId++;
    Say(StatisticsMessage(m_StepsId, meters, dayStart, "5minute"));
}

}
