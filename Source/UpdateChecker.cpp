#include "UpdateChecker.h"
#include "AppSettings.h"

#include <juce_events/juce_events.h>

#include <thread>

/* Definido en CMakeLists a partir de PROJECT_VERSION: una sola fuente para la
   version del build. */
#ifndef FLOODO_PLUGIN_VERSION
 #define FLOODO_PLUGIN_VERSION "0.0.0"
#endif

namespace floodo::update
{
/* Las preferencias globales viven en floodo::brand; alias corto para no
   repetir el namespace en cada llamada. */
namespace AppSettings = ::floodo::brand::AppSettings;

namespace
{
const juce::String kProductId = "plg_opaline";   // fila de Opaline en la tabla `plugins`
const juce::String kSite      = "https://floodo.com.ar";

juce::String endpointUrl()
{
    return kSite + "/backend/api/update.php?product=" + kProductId;
}

int leadingInt (const juce::String& s)
{
    int i = 0;
    while (i < s.length() && juce::CharacterFunctions::isDigit (s[i]))
        ++i;

    return i == 0 ? 0 : s.substring (0, i).getIntValue();
}

Result parseBody (const juce::String& body, const juce::String& current)
{
    Result r;
    r.current = current;

    auto json = juce::JSON::parse (body);
    auto* o = json.getDynamicObject();
    if (o == nullptr)
    {
        r.status = Result::Status::Failed;
        r.error  = "Respuesta invalida del servidor.";
        return r;
    }

    r.latest = normalizeVersion (o->getProperty ("latest").toString());
    if (r.latest.isEmpty())
    {
        r.status = Result::Status::Failed;
        r.error  = "El servidor no publico una version.";
        return r;
    }

    const auto notes = o->getProperty ("notes_url").toString().trim();
    r.notesUrl = UpdateChecker::isTrustedUrl (notes) ? notes : kSite + "/plugins/";

    if (auto* dl = o->getProperty ("downloads").getDynamicObject())
    {
        const auto candidate = dl->getProperty (platformKey()).toString().trim();
        if (UpdateChecker::isTrustedUrl (candidate))
            r.downloadUrl = candidate;
    }

    if (auto* n = o->getProperty ("latest_notes").getDynamicObject())
        if (auto* arr = n->getProperty ("changes").getArray())
            for (const auto& c : *arr)
            {
                const auto line = c.toString().trim();
                if (line.isNotEmpty())
                    r.changes.add (line);
            }

    r.status = compareVersions (r.latest, current) > 0 ? Result::Status::Available
                                                       : Result::Status::UpToDate;
    return r;
}

Result fetchFromNetwork (const juce::String& current, juce::String& rawOut)
{
    Result r;
    r.current = current;

    int status = 0;
    auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                    .withHttpRequestCmd ("GET")
                    .withExtraHeaders ("Accept: application/json\r\n")
                    .withConnectionTimeoutMs (6000)
                    .withNumRedirectsToFollow (2)
                    .withStatusCode (&status);

    juce::String body;
    try
    {
        auto stream = juce::URL (endpointUrl()).createInputStream (opts);
        if (stream == nullptr)
        {
            r.status = Result::Status::Failed;
            r.error  = "No se pudo conectar.";
            return r;
        }

        body = stream->readEntireStreamAsString();
    }
    catch (...)
    {
        r.status = Result::Status::Failed;
        r.error  = "No se pudo conectar.";
        return r;
    }

    if (status != 200)
    {
        r.status = Result::Status::Failed;
        r.error  = status == 0 ? "Sin respuesta del servidor."
                               : "El servidor respondio HTTP " + juce::String (status) + ".";
        return r;
    }

    /* El JSON real pesa < 2 KB. Cualquier cosa enorme no es nuestro endpoint. */
    if (body.length() > 64 * 1024)
    {
        r.status = Result::Status::Failed;
        r.error  = "Respuesta inesperada del servidor.";
        return r;
    }

    rawOut = body;
    return parseBody (body, current);
}
} // namespace

juce::String currentVersion()
{
    return normalizeVersion (juce::String (FLOODO_PLUGIN_VERSION));
}

juce::String normalizeVersion (const juce::String& v)
{
    auto s = v.trim();
    if (s.startsWithChar ('v') || s.startsWithChar ('V'))
        s = s.substring (1).trimStart();

    return s;
}

int compareVersions (const juce::String& a, const juce::String& b)
{
    auto parts = [] (const juce::String& v)
    {
        auto core = normalizeVersion (v);

        const int dash = core.indexOfChar ('-');
        if (dash >= 0)
            core = core.substring (0, dash);

        const int plus = core.indexOfChar ('+');
        if (plus >= 0)
            core = core.substring (0, plus);

        return juce::StringArray::fromTokens (core, ".", "");
    };

    const auto pa = parts (a);
    const auto pb = parts (b);
    const int n = juce::jmax (pa.size(), pb.size());

    for (int i = 0; i < n; ++i)
    {
        const int x = leadingInt (i < pa.size() ? pa[i] : juce::String ("0"));
        const int y = leadingInt (i < pb.size() ? pb[i] : juce::String ("0"));

        if (x != y)
            return x < y ? -1 : 1;
    }

    return 0;
}

juce::String platformKey()
{
   #if JUCE_MAC
    return "macos";
   #else
    return "windows";
   #endif
}

Result cached()
{
    const auto raw = AppSettings::updateCache();

    Result r;
    r.current = currentVersion();

    if (raw.isEmpty())
        return r;

    return parseBody (raw, r.current);
}

UpdateChecker::UpdateChecker() : shared (std::make_shared<Shared>()) {}

UpdateChecker::~UpdateChecker()
{
    shared->alive = false;
}

bool UpdateChecker::autoCheckEnabled()
{
    return AppSettings::autoUpdateCheck();
}

void UpdateChecker::setAutoCheckEnabled (bool on)
{
    AppSettings::setAutoUpdateCheck (on);
}

bool UpdateChecker::dueForAutoCheck()
{
    const auto last = AppSettings::updateLastCheckMs();
    if (last <= 0)
        return true;

    constexpr juce::int64 day = 24LL * 60 * 60 * 1000;
    return juce::Time::currentTimeMillis() - last >= day;
}

void UpdateChecker::skipVersion (const juce::String& v)
{
    AppSettings::setSkippedVersion (normalizeVersion (v));
}

bool UpdateChecker::isSkipped (const juce::String& v)
{
    const auto skipped = normalizeVersion (AppSettings::skippedVersion());
    return skipped.isNotEmpty() && skipped == normalizeVersion (v);
}

bool UpdateChecker::isTrustedUrl (const juce::String& url)
{
    juce::URL u (url);
    if (! u.isWellFormed() || u.getScheme() != "https")
        return false;

    auto host = u.getDomain().toLowerCase();
    if (host.startsWith ("www."))
        host = host.substring (4);

    return host == "floodo.com.ar" || host.endsWith (".floodo.com.ar");
}

bool UpdateChecker::openLink (const juce::String& url)
{
    if (! isTrustedUrl (url))
        return false;

    return juce::URL (url).launchInDefaultBrowser();
}

void UpdateChecker::check (bool manual, std::function<void (const Result&)> onDone)
{
    auto s = shared;

    bool idle = false;
    if (! s->busy.compare_exchange_strong (idle, true))
        return; // ya hay un chequeo en curso

    /* Auto-check: respeta el opt-out y la ventana de 24 h. El manual siempre
       corre (es un click del usuario). */
    if (! manual && (! autoCheckEnabled() || ! dueForAutoCheck()))
    {
        s->busy = false;
        const auto r = cached();

        if (onDone)
            juce::MessageManager::callAsync ([s, onDone, r]
            {
                if (s->alive.load())
                    onDone (r);
            });

        return;
    }

    const auto current = currentVersion();

    std::thread ([s, onDone, current]
    {
        juce::String raw;
        const auto r = fetchFromNetwork (current, raw);

        if (raw.isNotEmpty())
            AppSettings::setUpdateCache (raw);

        /* Se sella SIEMPRE (exito o fallo): un servidor caido no debe provocar
           un request nuevo cada vez que el usuario abre el plugin. El manual
           ignora igual esta marca. */
        AppSettings::setUpdateLastCheckMs (juce::Time::currentTimeMillis());

        juce::MessageManager::callAsync ([s, onDone, r]
        {
            s->busy = false;

            if (s->alive.load() && onDone)
                onDone (r);
        });
    }).detach();
}
} // namespace floodo::update
