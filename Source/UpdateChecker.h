#pragma once

#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>
#include <memory>

/*
 * Chequeo de actualizaciones contra floodo.com.ar.
 *
 * Fuente de verdad: GET /backend/api/update.php?product=plg_TU_PLUGIN, que lee la
 * version publicada del changelog del plugin en la DB. El plugin NO decide que
 * version existe: solo compara la suya contra `latest`.
 *
 * Reglas de diseno:
 *  - Nunca descarga ni instala nada: expone la version y un link https que el
 *    usuario abre en su navegador (y solo de hosts de floodo).
 *  - Corre en un hilo propio, con timeout corto; si falla, falla en silencio.
 *  - Cachea el ultimo resultado en AppSettings: sobrevive al cierre del DAW y
 *    permite mostrar el aviso al abrir sin esperar a la red.
 *  - Auto-check cada 24 h, con opt-out.
 *  - Si el usuario ignora una version, no se vuelve a avisar hasta la proxima.
 */
namespace floodo::update
{
struct Result
{
    enum class Status
    {
        NotChecked,  // todavia no hay dato (ni cache ni red)
        Available,   // latest > current
        UpToDate,    // latest <= current
        Failed       // no se pudo consultar (red, HTTP, JSON)
    };

    Status status = Status::NotChecked;
    juce::String current;      // "1.4.0"
    juce::String latest;       // "1.4.1"
    juce::String downloadUrl;  // build para esta plataforma (puede estar vacio)
    juce::String notesUrl;     // changelog publico
    juce::StringArray changes; // bullets de la ultima entrada del changelog
    juce::String error;        // solo si status == Failed

    bool isAvailable() const noexcept { return status == Status::Available; }
};

/* Version de este build, normalizada (sin "v"). */
juce::String currentVersion();

/* " v1.4.0 " -> "1.4.0" */
juce::String normalizeVersion (const juce::String& v);

/* Comparacion por segmentos numericos: 1.4.10 > 1.4.9, 1.10.0 > 1.9.9.
   Devuelve -1, 0 o 1. No concatenar digitos: 1.10.0 -> 1100 rompe 2.0.0. */
int compareVersions (const juce::String& a, const juce::String& b);

/* "windows" | "macos" */
juce::String platformKey();

/* Ultimo resultado guardado en disco, sin tocar la red. */
Result cached();

class UpdateChecker
{
public:
    UpdateChecker();
    ~UpdateChecker();

    /* Lanza el chequeo en background; `onDone` corre en el message thread.
       manual = true ignora la ventana de 24 h. Si ya hay uno en curso, no hace
       nada (el primero gana). */
    void check (bool manual, std::function<void (const Result&)> onDone);

    static bool autoCheckEnabled();
    static void setAutoCheckEnabled (bool on);

    /* true si pasaron 24 h desde el ultimo intento (exitoso o no). */
    static bool dueForAutoCheck();

    /* "Skip this version": oculta el aviso hasta que aparezca una mayor. */
    static void skipVersion (const juce::String& v);
    static bool isSkipped (const juce::String& v);

    /* Solo https y solo hosts de floodo.com.ar (o subdominios). */
    static bool isTrustedUrl (const juce::String& url);
    static bool openLink (const juce::String& url);

private:
    struct Shared
    {
        std::atomic<bool> alive { true };
        std::atomic<bool> busy { false };
    };

    std::shared_ptr<Shared> shared;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UpdateChecker)
};
} // namespace floodo::update
