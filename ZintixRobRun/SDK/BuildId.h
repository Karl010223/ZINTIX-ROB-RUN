#pragma once
// Build-Kennung.  Wird von der CI vor dem Kompilieren mit der echten
// Git-Commit-ID + Build-Nummer ueberschrieben, damit im Debug-Log
// eindeutig steht, welcher Build eine Session geschrieben hat.
// Lokaler Default, wenn die CI die Datei nicht ersetzt:
#ifndef ZX_BUILD_ID
#define ZX_BUILD_ID "dev-local"
#endif
