# Toegankelijkheidsverklaring / Accessibility Statement (EN 301 549 & WCAG 2.1 AA)

**Arento OS** streeft naar volledige naleving van **WCAG 2.1 niveau AA** en de Europese norm **EN 301 549** voor gebruik in onderwijs en overheid.

## Ondersteunde toegankelijkheidsvoorzieningen
- **Toetsenbordnavigatie**: volledige bediening via `Tab`, `Shift+Tab`, pijltjestoetsen, `Spatie` en `Enter` met zichtbare focusringen.
- **Schermlezers (AT-SPI / Orca)**: geautomatiseerde `accessibleName`- en `accessibleDescription`-dekking op bedieningselementen (`A11yI18n::ensureAccessibleTree`).
- **Braille**: Unicode Braille-weergave & `brltty`-ondersteuning (25H2 Braille Viewer-equivalent).
- **Kleur & Visus**: wiskundige GLSL-kleurfilters (deuteranopie, protanopie, tritanopie, grijswaarden), Hoog-contrastthema's, schermvergrootglas (`Volledig scherm` / `Lens` / `Gedokt`) en muisaanwijzer-indicator (`Ctrl`).
- **Gehoor & Spraak**: live ondertiteling met lokale Whisper-modellen (`ggml-base`/`ggml-small`), visuele flitsmeldingen, PipeWire Mono-audio en lokale spraakbediening (Voice Access).
- **Motoriek**: XKB Plaktoetsen, Filtertoetsen en Muistoetsen (`xkbset`).
- **Meertaligheid & RTL**: 12 talen met live taalwissel zonder herstart en automatische RTL-spiegeling voor Arabisch en Hebreeuws.

## Feedback & Contact
Meld toegankelijkheidsproblemen via GitHub Issues met het label `accessibility`.
