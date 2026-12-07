# Registro de Progreso del Port — Immortal Dusk (PS Vita)

---

## Estado General del Proyecto

| Subsistema | Estado | Notas |
|---|---|---|
| **Entorno & Toolchain** | ✅ Completado | CMakeLists.txt, build.sh, gitignore y scripts de deploy listos |
| **Decompilación & Símbolos** | ✅ Completado | JADX (APK) y Ghidra + Angr (libaist-jni.so) completados |
| **Loader C/C++ (so_util)** | ✅ Completado | Carga de libaist-jni.so y resolución de símbolos libc |
| **Entorno FalsoJNI** | ✅ Completado | Callbacks JNI implementados (getRes, getModel, getNumber, etc.) |
| **Pipeline Gráfico (Software / vitaGL)** | ✅ Completado | Render loop con quad 960x544 y textura RGB565 (800x480) |
| **Entrada (Táctil / Botones)** | ✅ Completado | handleCletEvent mapeado a Front Touch y controles físicos |
| **Sistema de Audio** | ✅ Completado | Mezclador multi-voz nativo (WAV PCM para SFX y minimp3 para BGM) |
| **Guardado / Persistencia** | ✅ Completado | ux0:data/immortaldusk/saves/ ruteado en initJni |
| **LiveArea & Empaquetado VPK** | ✅ Completado | VPK y ELF generados exitosamente con VitaSDK |

---

## Registro Cronológico de Fases

### Fase 1: Configuración del Entorno y Herramientas (Completada)
* **Fecha:** 2026-08-14
* **Acciones realizadas:**
  1. Repositorio Git inicializado con `.gitignore` que excluye estrictamente archivos comerciales (APKs, OBBs, ZIPs, `.so` originales, decompilados y volcados de memoria).
  2. Adaptación completa de `porting_tools/`:
     * `manage_vita.py` configurado para el Title ID `IMMDUSK01` y rutas `ux0:data/immortaldusk/`.
     * `build_and_install.sh` adaptado para `immortal_dusk.vpk`.
     * `parse_dump.py` configurado con soporte para resolución de símbolos en `libaist-jni.so`.
  3. Creado script `build.sh` con staging en `/tmp/immortaldusk-src` para evitar el bug de rutas con espacios en `vita-pack-vpk`.
  4. Habilidad `psvita-porting` y sus 15 guías de referencia instaladas en `.agents/skills/psvita-porting/` y configuración global.

### Fase 2: Decompilación y Análisis Estático (Completada)
* **Fecha:** 2026-08-14
* **Hallazgos Técnicos:**
  1. **APK:** Decompilado con JADX en `decompiled/apk_jadx/`.
     * Activity principal: `com.gamevil.ast.global.SkeletonLauncher`.
     * Render view: `com.gamevil.ast.global.MainView` ejecuta `runC(short[] sBuf)` dentro de un thread de actualización.
  2. **Binario Nativo (`libaist-jni.so`):**
     * Decompilado con Ghidra & Angr (`decompiled/libaist-jni_armeabi/ghidra/out_ghidra.c`, 83.600+ líneas).
     * Arquitectura: 32-bit ARM (`armeabi`).
     * Motor gráfico: Rasterizador por software 2D puro en C que escribe directamente a un búfer RGB565 de 800x480.
     * Imports: Únicamente funciones estándar de `libc` (sin dependencias directas de GLES).
     * Puntos de entrada JNI: `initJni`, `startC`, `runC`, `eventC`, `resumeC`, `resultlanguage`, `netRecv`, `netState`.
     * Callbacks requeridos desde C a Java: `getRes`, `sndPlay`, `sndStop`, `vibStart`, `selected_lang`, `chkImemory`, `getModel`, `getNumber`.

### Fase 3: Bootstrap del Loader y Compilación (Completada)
* **Fecha:** 2026-08-14
* **Acciones realizadas:**
  1. **`source/java.c`**: Implementación completa de FalsoJNI para `SkeletonLauncher`:
     * `getRes`: Carga dinámica de archivos desde `ux0:data/immortaldusk/assets/` con sanitización de ruta.
     * `getNumber` y `getModel`: Generación de arreglos `byte[]` (`()[B`) con identificadores compatibles.
     * `select_lang` / `selected_lang`: Forzado de idioma a Inglés (`1`).
     * `chkImemory`: Retorno de memoria disponible.
     * Stubs de red, IAP y banners publicitarios.
  2. **`source/main.c`**:
     * Inicialización de VitaGL con renderer de quad texturizado (RGB565 800x480 escalado a 960x544).
     * Mapeo de eventos táctiles (`sceTouchPeek`) y botones físicos hacia `eventC`.
     * Bucle principal ejecutando `runC`, actualización de textura y `gl_swap()`.
     * Sistema de logging `game_log` hacia consola y archivo `ux0:data/immortaldusk/logs/game.log`.
  3. **Compilación**:
     * `build/immortal_dusk.vpk` y `build/immortal_dusk.elf` generados exitosamente con VitaSDK.

### Fase 4: Integración del Sistema de Audio Nativo (Completada)
* **Fecha:** 2026-08-14
* **Acciones realizadas:**
  1. **Motor de Audio (`source/audio.h`, `source/audio.cpp`)**:
     * Implementación basada en la arquitectura probada de Prince of Persia Vita.
     * Cero dependencias de stdio/FILE*: lectura directa con `sceIoOpen`/`sceIoRead`.
     * Hilo mezclador con `sceAudioOutOpenPort` a 44100 Hz estéreo con buffer de 2048 muestras (~46 ms) para cero underruns.
     * Decodificador de streaming y bucle BGM con `mp3dec_ex_open_buf` en memoria.
     * Parser en memoria de WAV PCM de 16-bit con caché (`SfxSample`) y 12 voces polifónicas.
     * Limitador de saturación suave (`soft_clip16`) con `SOFT_CLIP_THRESHOLD = 0.92f`.
  2. **Herramientas de Preparación de Datos (`porting_tools/prepare_data_files.sh`)**:
     * Extracción y organización de 164 MB de assets, sonidos y librería nativa en `ux0:data/immortaldusk/`.

### Fase 5: Mapeo de Controles Físicos y Preparación Final (Completada)
* **Fecha:** 2026-08-14
* **Acciones realizadas:**
  1. **Mapeo de Controles (`source/main.c`)**:
     * **Stick Analógico Izquierdo & D-Pad**: Movimiento omnidireccional analógico/digital mapeado hacia el joystick virtual de combate en `(110, 370)` con radio 60 y normalización de vector.
     * **Botón $\times$ (Cruz)**: Ataque principal / Interacción / Diálogo en `(700, 380)`.
     * **Botón $\square$ (Cuadrado)**: Habilidad 1 en `(620, 420)`.
     * **Botón $\triangle$ (Triángulo)**: Habilidad 2 en `(620, 310)`.
     * **Botón $\bigcirc$ (Círculo)**: Habilidad 3 en `(700, 260)`.
     * **Gatillo R1**: Habilidad 4 en `(770, 310)`.
     * **Gatillo L1**: Poción de Vida (HP) en `(420, 450)`.
     * **Botón Select**: Poción de Maná (MP) en `(480, 450)`.
     * **Botón Start**: Menú principal / Pausa en `(760, 35)`.
     * **Pantalla Táctil Frontal**: Muestreo continuo 1:1 para menús, inventario y navegación.
  2. **LiveArea**:
     * Iconos, fondos, splash screen y template XML configurados con Title ID `IMMDUSK01`.
  3. **Compilación**:
     * `immortal_dusk.vpk` y `immortal_dusk.elf` generados con soporte completo de controles físicos y táctiles.

### Fase 6: Menú de opciones + traducción ES/PT (Implementada, falta prueba en consola)
* **Fecha:** 2026-11-13
* **Formato de texto verificado en `libaist-jni.so`** (no supuesto):
  * `MC_knlGetResourceID` convierte `/txt/X` en `txte/X` cuando `language_chk != 0` (inglés) y lo pide a `getRes` → `jni_getRes` (java.c).
  * `getText` / `Item_Name_Parsing` releen el archivo completo en cada consulta: entrada = `#<id>\r\n<cuerpo>` hasta el siguiente `#` (no puede haber `#` en el texto); `\r` = salto forzado en `text_parsing`. Los diálogos llevan una línea `9 dígitos + hablante` que se conserva.
  * `string_loading("/txt/dis_str.txt")` carga 1 sola vez las primeras 190 líneas en `char[50]` (etiquetas de menú); las líneas 89 y 127 se copian además a `notice_str` con `memcpy(..,30)`.
  * Buffers fijos: nombres `char[30]`, nombres de misión `char[20]`, `item_contents[200]`, `Str_Talk[1000]`. Fuente ASCII + EUC-KR → acentos plegados a ASCII.
* **Loader:**
  1. `source/java.c`: si hay idioma activo, `txte/X` se sirve desde `assets/txte_spa|txte_por/X`; si no existe, inglés.
  2. `source/menu.c` (nuevo): menú Start+Select con el juego pausado, dibujado con la fuente 8x8 de debugScreen (x2) sobre el último frame oscurecido. Remapeo de las 8 acciones (cruz, cuadrado, triángulo, círculo, L1, R1, Select, Start), modo de FPS (`AUTO` = comportamiento anterior, `ORIGINAL` = respeta el *Game Speed* del juego como Android, `60` fijo), idioma ENGLISH/ESPANOL/PORTUGUES en vivo. Persistencia en `ux0:data/immortaldusk/controls.txt`.
  3. `source/main.c`: botones leídos de `menu_binding`; `set_text_language()` cambia 4 textos fijos del .so (`The item has been purchased`, `%d Gold`, `Need.P`, `Own.P`) solo si el texto original + relleno NUL coinciden (md5 e6451e00...) y recarga `dis_str` con `string_loading`.
  4. `CMakeLists.txt`: + `source/menu.c`; se quitó `source/reimpl/egl.c` porque el `libvitaGL.a` actual del SDK ya trae EGL (definiciones duplicadas al enlazar). El .so no importa EGL/GL.
* **Traducción:** `scripts/txt_lang.py` (`export/build/test/zip`), plantillas en `immortaldusk_translation/es|pt/`. Traducidas 1616/2212 cadenas únicas por idioma (UI, dis_str, objetos, descripciones, habilidades, misiones/objetivos, ayuda, consejos, NPCs, narración `event_explain`). Quedan en inglés: nombres propios, los popups de compra con `$`/huecos para números, y el diálogo de historia (`game_event_str`, `m_quest_str`, `s_quest_str`).
* **Paquete:** `build/immortaldusk_vita_traduccion_ES_PT.zip` (copiar `immortaldusk/` a `ux0:data/`).
* **Pendiente en consola:** abrir/cerrar menú, remapeo, cambio de idioma en vivo, que ningún texto traducido desborde cajas, y los 4 textos del .so.

### Fase 7: Diálogo completo ES/PT + fuente con acentos (Implementada, falta prueba en consola)
* **Fecha:** 2026-11-14
* **Diálogo:** traducidos `game_event_str` (1658 cadenas únicas), `m_quest_str` (764) y `s_quest_str` (474) en ES y PT. Los diálogos se ajustan solos (`text_parsing`) y caben en `Str_Talk[1000]`. Se conserva la línea `9 dígitos + hablante`.
* **Popups de compra con `$` / huecos:** traducidos los 22. Una herramienta auxiliar alinea cada `$` y cada hueco de espacios en la misma columna que el inglés. La fuente es de ancho fijo de 12 px (los números se dibujan encima de esos huecos). Las líneas de fecha `Y M D H M` se dejan igual y solo cambia el texto final.
* **Fuente con acentos** (`source/accent_font.c`):
  * Todo el texto pasa por `DrawStringLen` (ASCII → `xFont_ASCiiDraw`, avance 12 px; pares ≥0x80 → `xFont_HangulDraw`, avance 18 px).
  * Los acentos se codifican como `0xC9A1+i`, la fila definida por el usuario de KS X 1001: nunca la usa el coreano y el camino Hangul original no dibuja nada con ella.
  * `DrawStringLen` y `StrWidth` se reemplazan (`hook_thumb`) por copias en C fieles al desensamblado. Para esos códigos dibujan, con el `drawFontImage` del propio juego (mismo color y alpha), una hoja de 30 glifos que se arma en tiempo de ejecución desde `m_ifont` (imagen 380x128: minúsculas en y=90, mayúsculas en y=74, signos en y=110): la letra base del juego más un trazo de acento de 2 px. ¿ y ¡ son el ? y el ! rotados 180°. Avance de 12 px, igual que ASCII.
  * Guarda: solo se instala si los primeros bytes de ambas funciones coinciden. Si no, `java.c` pliega los códigos a la letra base ASCII al servir los archivos traducidos (fallback automático).
  * `scripts/txt_lang.py`: `ACCENTS` (mismo orden que `acc_base` en C). Lo que no está en la tabla se pliega a ASCII. Límites en bytes (un acento = 2 bytes).
* **Reacentuado** de las traducciones anteriores (que estaban en ASCII): mapa palabra sin acento → con acento, sacado del diálogo nuevo, más sufijos `-ción/-sión` y `-ção/-ções`. Se excluyeron las palabras ambiguas (esta/está, e/é, mas/más...) y se corrigieron a mano los falsos positivos (`Costo`, `Espada Nego`, `restaura`, `combina`...).
* **Resultado:** 4532/5108 (ES) y 4534/5108 (PT) cadenas únicas. Lo que sigue en inglés son nombres propios (438 nombres de objetos, NPCs, monstruos, nombres de habilidades), `MENU1/2`, datos de contacto de KNETP/Gamevil y la ayuda de contacto (`help` #91).
* **Ruta real de datos:** el loader usa `ux0:data/immortaldusk/` (CMake `DATA_PATH`, `java.c` `ASSETS_PATH`, `main.c`). `.psvita-toolkit.json` dice `inmortaldusk` (sin la "m"), pero eso solo afecta al toolkit, no al juego.
* **Pendiente en consola:** que los acentos se vean y queden bien alineados (minúsculas y mayúsculas), ¿/¡, que los diálogos largos paginen bien y que los popups `$` dejen los números en su hueco.

---

## Estado de Entrega & Pruebas en Hardware Real
1. **Compilación:** 100% exitosa con VitaSDK (`build/immortal_dusk.vpk`).
2. **Archivos de Datos:** 164 MB listos en `ux0_data/immortaldusk/`.
3. **Herramienta de Gestión:** `porting_tools/manage_vita.py` lista para despliegue por FTP / USB / WiFi en la PS Vita física.
