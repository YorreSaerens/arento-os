# Arento OS — Plug-in SDK (`src/pluginapi.h`)

Derden en community-ontwikkelaars kunnen Arento OS uitbreiden met eigen **Zoekproviders** en **Verkenner-contextacties** via `ArentoPlugin::Registry::instance()`.

## Voorbeeld: Aangepaste Verkenner-actie registreren
```cpp
#include "pluginapi.h"

ArentoPlugin::Registry::instance().registerExplorerAction({
    "mijn-plugin.hash",
    "Bestand controleren met Mijn Plugin",
    [](const QString &filePath) {
        // Verwerk geselecteerd bestand
    }
});
```

## Voorbeeld: Zoekprovider registreren
```cpp
ArentoPlugin::Registry::instance().registerSearchProvider(
    [](const QString &query) -> QList<ArentoPlugin::SearchResult> {
        // Retourneer aangepaste zoekresultaten
        return {};
    });
```
