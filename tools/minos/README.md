# `minos` — comprobador de reproducción y comparación QA

`minos` (antes `ayther_audio_qa`) reproduce tomas grabadas (`.ayr`/`.arp`) o
guiones de mando (`timeline` 006 y `timeline 2.0`) mediante una compilación QA de
Runtime y conserva evidencia técnica reabrible: hechos, PCM, puntos de control,
resúmenes y `frame-digests.bin`. También permite comparar dos configuraciones
o núcleos lado a lado (`--compare`) sobre cinco ejes (`inputs`, `hd`, `audio`,
`video`, `game_state`). Sólo acredita ejecución, integridad y equivalencia
técnica entre lados; no sustituye la evaluación visual humana.

- Diseño y formato de evidencia: [docs/audio-qa-evidence.md](../../docs/audio-qa-evidence.md)
- Codificación de hechos: [docs/audio-qa-fact-format.md](../../docs/audio-qa-fact-format.md)
- Interfaz gráfica (launcher): [tools/doki/README.md](../doki/README.md)
- Controles de la ventana de inspección: [docs/input-map.md](../../docs/input-map.md#replay-qa-window)
- Guía de desarrollo: [docs/development.md](../../docs/development.md)

## Compilación e instalación

El comprobador y Runtime deben proceder de la misma compilación QA:

```powershell
# Variante estándar (libretro)
$env:AYTHER_ENGINE_PREFIX = & ./tools/bootstrap_ayther_engine_qa.ps1
cmake --preset windows-qa
cmake --build --preset windows-qa --target ayther_runtime minos doki
cmake --install out/build/windows-qa --config RelWithDebInfo --prefix <nuevo-prefijo>

# Variante con proveedor nativo Tessera
$env:AYTHER_ENGINE_PREFIX = "$(& ./tools/bootstrap_ayther_engine_qa.ps1 -Variant engine-vpx-native);$(& ./tools/bootstrap_tessera.ps1)"
cmake --preset windows-qa-native
cmake --build --preset windows-qa-native --target ayther_runtime minos doki
```

La instalación deja `bin/ayther_runtime.exe`, `bin/minos.exe` y `bin/doki.exe`
junto con sus DLLs, shaders y fuentes.

## Comandos

| Comando | Propósito |
| --- | --- |
| `check` | Valida una solicitud, ejecuta cada toma o guion en Runtime y publica la evidencia confirmada. |
| `query --index <query-index.toml> --run-id <id> --producer-id <id> --sequence <n> [--language es\|en]` | Consulta una relación guardada en la evidencia. |
| `audit --run-directory <dir> --run-id <id> --expected-assignments <n> [--language es\|en]` | Reabre y audita la evidencia de una campaña. |
| `options --format toml` | Imprime el inventario de opciones de esta compilación en TOML. |
| `describe --format json` | Publica el descriptor dinámico de opciones, capacidades y versiones para Doki. |
| `serve` | Inicia el servidor JSON línea a línea consumido por Doki (`describe`, `validate`, `launch`). |

Ejemplo mínimo de `check`:

```powershell
& <prefijo>\bin\minos.exe check `
  --runtime <prefijo>\bin\ayther_runtime.exe `
  --provider libretro `
  --rom <juego.md> --core <core.dll> `
  --pack <juego.ay> --trust-registry <trust.toml> `
  --take <toma.arp> `
  --output <raiz-evidencia> --request-id <id-unico> --language es
```

## Opciones de `check`

| Opción | Valor | Defecto | Regla |
| --- | --- | --- | --- |
| `--runtime` | ruta | obligatoria | Ejecutable de Runtime con contratos `2.0` (`1.0`/`1.1` en modo compatibilidad) y capacidades requeridas. |
| `--provider` | `libretro` \| `tessera` | `libretro` | Proveedor de emulación del lado principal (`a`). |
| `--rom` | ruta | obligatoria | Imagen de ROM del juego. |
| `--core` | ruta | resuelta | Núcleo Libretro (obligatorio si `--provider libretro` y no se resuelve desde manifiesto/referencia/configuración). |
| `--take` | ruta, repetible | — | Toma grabada (`.ayr` / `.arp` v2–v11). Conserva el orden y permite repeticiones. |
| `--timeline` | ruta, repetible | — | Guion de mando (`timeline` 006 o `timeline 2.0`). Se ejecuta después de las tomas; requiere `timeline_replay_v1`. |
| `--output` | ruta | obligatoria | Raíz de destino de evidencia (libro de registro + directorios exclusivos por ejecución). |
| `--pack` | ruta | ninguno | Pack `.ay`; si se omite se ejecuta en modo «Sin pack». |
| `--pack-mode` | `hd` \| `original` | `hd` | `original` equivale a ejecutar sin pack. |
| `--trust-registry` | ruta | ninguno | Registro de confianza del pack cuando la política lo exige. |
| `--reference` | ruta | ninguno | Archivo de referencia que aporta núcleo y condiciones no explicitadas. |
| `--play-manifest` | ruta | ninguno | Manifiesto `launch.toml` de Play CE con el mismo rol que `--reference`. |
| `--request-id` | texto | generado | 1–256 bytes imprimibles. Reutilizarlo sólo para reintentos idempotentes. |
| `--language` | `es` \| `en` | `es` | Idioma de mensajes de `minos` y de la ventana de reproducción. |
| `--presentation` | `none` \| `visible` | `none` | Ejecución sin ventana (`headless`) o con ventana de inspección visible. |
| `--at-end` | `inspect` \| `close` | `inspect` | Al terminar la última ejecución visible: pausar para inspección o cerrar automáticamente (`close_at_end_v1`). |
| `--profile` | id | — | Perfil de pack (sólo aplica con pack cargado). |
| `--subsystems` | entero sin signo | — | Máscara de subsistemas. |
| `--mute-buses` | entero sin signo | — | Máscara de buses silenciados. |
| `--video-output` | id | — | Salida de vídeo (`--output` de Runtime). |
| `--patch` | ruta | — | Parche de ROM. |
| `--shaders` | `on` \| `off` | — | Shaders de presentación. |
| `--core-option` | `clave=valor`, repetible | — | Opción de núcleo para el lado principal (`a`). |
| `--compare` | bandera | `false` | Activa la comparación dual lado `a` contra lado `b`. |
| `--b-runtime` | ruta | igual a `a` | Ejecutable de Runtime para el lado `b` (requiere `--compare`). |
| `--b-provider` | `libretro` \| `tessera` | `libretro` | Proveedor del lado `b` (requiere `--compare`). |
| `--b-core` | ruta | — | Núcleo Libretro del lado `b` (requiere `--compare`). |
| `--b-core-option` | `clave=valor`, repetible | — | Opciones de núcleo específicas del lado `b` (requiere `--compare`). |
| `--tolerance-hd` | entero sin signo | `2` | Desfase máximo de frames permitido en el eje `hd` (0–600). |
| `--tolerance-audio` | entero sin signo | `2` | Desfase máximo de frames permitido en el eje `audio` (0–600). |
| `--blocking-axes` | lista CSV | `inputs,hd,audio` | Ejes bloqueantes del veredicto (`inputs`, `hd`, `audio`, `video`, `game_state`). |

## Guiones de mando (`timeline` 006 y `timeline 2.0`)

- **Cabecera `timeline 2.0`:** declara `timeline 2.0` y una línea de inicio:
  - `start power_on`
  - `start state <ruta>` (gramática 006 heredada)
  - `start state <selector> <ruta>` (uno por familia/núcleo en `timeline 2.0`, p. ej. `gpgx` o `tessera@0.2`; acepta sombra FM `.fm` contigua cuando el estado lo requiere).
- **Acciones:** `wait <duración>`, `press <botones> <duración>`, `hold <botones> <duración>`, `down <botones>`, `up <botones>`, sobre botones Genesis/Mega Drive (`up`, `down`, `left`, `right`, `a`, `b`, `c`, `x`, `y`, `z`, `start`, `mode`) y duraciones en frames (`120f`) o segundos (`2s`).
- **Compilación compartida en `--compare`:** si ambos lados comparten región
  de timing, `minos` compila el guion una única vez (`compile_fps_v1`) y
  entrega el artefacto compilado fijado por SHA-256 a ambos lados.

## Sistemas, proveedores y capacidades

- **Sistemas y familias anunciados:** `megadrive` (familias `gpgx` bajo
  `libretro` y `tessera` bajo el proveedor nativo `tessera`).
- **Capacidades de Runtime requeridas:** `take_replay`, `pack_inventory`,
  `detector_ingress`, `selection_trace`, `playback_lifecycle`,
  `mixer_contributions`, `sample_alignment`, `output_capture`,
  `bounded_cancel`, `trace_integrity`, `visible_replay_v1`, `inspection_v1`,
  `timeline_replay_v1`, `close_at_end_v1`, `provider_libretro_v1`,
  `compile_fps_v1`, `frame_digests_v1`, `provider_tessera_v1`,
  `take_format_v10`, `take_format_v11`.

## Formatos de entrada y evidencia

- **Tomas ARP:** lectura y validación de versiones `v2` a `v11` (`take_id` en
  `v10`/`v11`, cola FM en `v9+`, estados `TSCHK001` en `tessera` y `AYTHSTAT`
  en `gpgx`).
- **Evidencia (`contracts.evidence 2.0`):**
  - `requests/<run_id>/request-summary.toml` (`schema_version = 2`,
    `execution_identity`, `side`, `position`, `state_selector`,
    `state_family`, `core_identity` y bloque `[comparison]` con el SHA-256 del
    informe).
  - `requests/<run_id>/comparison-report.toml` (formato `minos.comparison`
    `1.0` publicado de forma atómica).
  - `runs/<run_id>/frame-digests.bin` (formato `minos.digests` `1.0`, registros
    de 71 bytes por frame con `frame`, `inputs_mask`, presencia y digests
    SHA-256 de vídeo y RAM).
  - Hechos `AQF4` (`2.0` en escritura; lectura compatible de `1.0`–`1.4`) y
    bloques PCM `.aqp` (`AYTPCM01` `2.0` en escritura; lectura compatible `1.x`).

## Códigos de salida

Prioridad de agregación: `4 > 3 > 5 > 2 > 6 > 0`.

| Código | Significado |
| ---: | --- |
| `0` | Éxito: un solo núcleo terminado o comparación `equivalent` / `equivalent_with_offset`. |
| `2` | Incompleta o fallida: comparación con veredicto `incomplete` o ejecución sin fin natural. |
| `3` | Error de uso: opciones inválidas o desconocidas en la línea de órdenes. |
| `4` | Fallo de preservación: no se pudo conservar o confirmar la evidencia mínima. |
| `5` | Rechazada en preflight antes de admitir la ejecución (incluidos rechazos de comparación). |
| `6` | Divergente: comparación terminada con veredicto `divergent`. |

## Líneas `minos_*` legibles por máquina

- `minos_audit:`, `minos_diagnostic:`, `minos_effective:`, `minos_error:`,
  `minos_message[es|en]:`, `minos_query:`, `minos_replay:`, `minos_status:`,
  `minos_summary:`, `minos_usage:`, `minos_warning:`.
- `minos_compare position=<n> verdict=<v> inputs=<o>:<f> hd=<o>:<f> audio=<o>:<f> video=<o>:<f> game_state=<o>:<f>`
- `minos_compare request verdict=<v> positions=<n> inputs=<o>:<p/f> hd=<o>:<p/f> audio=<o>:<p/f> video=<o>:<p/f> game_state=<o>:<p/f>`

## Tabla de correspondencia (`CodeRenameTable`)

Esta tabla coincide fila a fila con `code_rename_table()` en
[code_rename_table.cpp](code_rename_table.cpp):

| Identificador v1 (`audio_qa`) | Identificador v2 (`minos`) | Tipo |
| --- | --- | --- |
| `audio_qa_audit` | `minos_audit` | `line_prefix` |
| `audio_qa_diagnostic` | `minos_diagnostic` | `line_prefix` |
| `audio_qa_effective` | `minos_effective` | `line_prefix` |
| `audio_qa_error` | `minos_error` | `line_prefix` |
| `audio_qa_message` | `minos_message` | `line_prefix` |
| `audio_qa_query` | `minos_query` | `line_prefix` |
| `audio_qa_replay` | `minos_replay` | `line_prefix` |
| `audio_qa_status` | `minos_status` | `line_prefix` |
| `audio_qa_summary` | `minos_summary` | `line_prefix` |
| `audio_qa_usage` | `minos_usage` | `line_prefix` |
| `audio_qa_warning` | `minos_warning` | `line_prefix` |
