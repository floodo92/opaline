#pragma once

#include <juce_core/juce_core.h>

namespace floodo::brand
{
/* Preferencias GLOBALES del usuario (no del proyecto): persisten entre
   instancias, proyectos y sesiones. Se guardan fuera del estado del plugin
   para que un proyecto no las sobreescriba. */
namespace AppSettings
{
    /* ==== Chequeo de actualizaciones ==== */

    /* Toggle "buscar actualizaciones automaticamente" (una vez por dia). */
    bool autoUpdateCheck();
    void setAutoUpdateCheck (bool on);

    /* JSON crudo del endpoint, tal cual llego. Se guarda para poder mostrar el
       aviso al abrir el plugin sin esperar a la red. */
    juce::String updateCache();
    void setUpdateCache (const juce::String& json);

    /* Milisegundos epoch del ultimo INTENTO de chequeo (0 = nunca). */
    juce::int64 updateLastCheckMs();
    void setUpdateLastCheckMs (juce::int64 ms);

    /* Version que el usuario decidio ignorar ("1.4.1"), vacia si ninguna. */
    juce::String skippedVersion();
    void setSkippedVersion (const juce::String& v);
}
} // namespace floodo::brand
