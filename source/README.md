# Inkling

Bloc de notas nativo, con pestañas, rápido y que **nunca pierde lo que escribes**.
C++20 + Qt 6 Widgets, sin WebView. Funciona en Windows 10/11 y en Linux (X11 y Wayland), en PCs x86-64 y ARM64.

**Software libre con licencia [MIT](LICENSE).** Descargas: [Inkling-releases](https://github.com/Amariless/Inkling-releases/releases) · Código fuente: [Inkling-releases/source](https://github.com/Amariless/Inkling-releases/tree/main/source) (y un `Inkling-X.Y.Z-source.tar.gz` en cada versión).

- Arranque: ~25 ms hasta mostrar la ventana, binario de 1,4 MB y ~55 MB de RAM en vacío.
- Un archivo de 23 MB (400.000 líneas) abre en ~1 s, en modo texto plano.

## Funciones

**Escritura**
- Títulos, negrita, cursiva, tachado, código, enlaces, citas, bloques de código, líneas horizontales.
- Bloques de código con resaltado de sintaxis para 28 lenguajes (C, C++, C#, Java, JavaScript, TypeScript, Python, Go, Rust, Kotlin, Swift, PHP, Ruby, SQL, HTML, CSS, JSON, YAML, Bash, PowerShell…). El lenguaje se elige en la esquina del bloque o escribiendo ```` ```python ````, y un botón copia el bloque entero.
- Listas con viñetas, numeradas y de tareas (casillas clicables) con anidado por Tab y Shift+Tab.
- **Tablas Markdown**: Formato ▸ Insertar tabla, o escribir `| a | b |` + Intro. Tab y Shift+Tab pasan de celda (Tab en la última añade una fila), Intro baja de fila, Shift+Intro hace un salto dentro de la celda y Ctrl+Intro sale de la tabla. Con clic derecho se añaden o quitan filas y columnas y se alinea cada columna. Se guardan como tablas GFM alineadas (`| --- | :-: |`).
- Formato al escribir, como el Bloc de notas de Windows 11:
  - `# ` a `###### ` crean títulos.
  - `- `, `1. ` y `[ ] ` crean listas.
  - `> ` crea una cita; ```` ``` ```` + Intro abre un bloque de código; `---` + Intro inserta una línea.
  - `**negrita**`, `*cursiva*`, `~~tachado~~` y `` `código` `` se convierten al cerrar la marca.
  - `[texto](url)` se convierte en enlace y las direcciones web se enlazan solas.
- En listas: Intro o Shift+Intro crean el siguiente punto y Ctrl+Intro sale de la lista. Intro en un punto vacío sale de la lista (o baja un nivel) y Retroceso al inicio quita la viñeta.
- Retroceso en un primer renglón vacío sube el renglón siguiente.
- `----` crea una línea horizontal al instante; Retroceso en la línea siguiente la devuelve a texto.
- Ctrl+Z deshace la última conversión automática, de modo que `- ` vuelve a ser texto.
- **Imágenes**: `![texto](ruta)` se ve como la imagen, en su línea, dentro del texto o en una celda de tabla. Las rutas son relativas a la carpeta de la nota (también valen rutas absolutas, `file:`, `data:` y direcciones web, que se descargan en segundo plano). Pegar una captura la guarda como PNG en una carpeta `images` junto a la nota; soltar archivos de imagen o Formato ▸ Insertar imagen añade la referencia. Clic derecho ▸ Abrir imagen la abre en el visor del sistema. Las imágenes nunca son más anchas que la página y las que faltan se ven como un recuadro con su nombre.
- Se guarda en **Markdown estándar (.md)**, una línea del archivo por línea del editor. Los `.txt` y los archivos grandes abren en **texto plano**, que también continúa listas y respeta la sangría y puede mostrar números de línea (Ver ▸ Números de línea).
- Pasar una nota de texto plano a Markdown (o al revés) cambia también la extensión del archivo al guardar: `notas.txt` pasa a `notas.md`.
- Deshacer ilimitado agrupado por palabras. El historial se conserva aunque muevas la pestaña a otra ventana.
- Al pegar desde la web se conserva solo lo que Markdown puede expresar; Ctrl+Shift+V pega sin formato. Pegar una lista sobre un punto vacío la deja en ese mismo renglón.
- **Compatible con notas de Obsidian, Jekyll y Pandoc**: el *front matter* YAML (`---` al inicio), las notas al pie (`[^1]`), los enlaces entre notas (`[[otra nota]]`, `![[imagen]]`) y las fórmulas (`$x^2$`, bloques `$$`) se guardan tal cual. Ctrl+clic en `[[nota]]` la abre (la busca junto a la nota y en sus subcarpetas, y si no existe ofrece crearla) y en `[^1]` salta a su definición. Las fórmulas se muestran con color propio y los bloques `$$` con resaltado LaTeX (no se dibujan como fórmula: eso exigiría un motor web).
- **Varios cursores y selección en columna**: Alt+arrastrar selecciona una columna; Alt+clic añade un cursor; Ctrl+Alt+↑/↓ añade cursores arriba o abajo; Ctrl+Shift+L selecciona todas las apariciones de la palabra. Escribir, borrar, moverse, copiar y pegar actúan en todos (pegar una columna reparte una línea por cursor). Esc vuelve a uno.
- Corrector ortográfico (Hunspell) con sugerencias, «añadir al diccionario» e «ignorar». El AppImage y la versión de Windows traen diccionarios de español, inglés, portugués, francés, alemán e italiano (de LibreOffice).

**Pestañas y ventanas**
- Arrastra una pestaña fuera de la ventana para convertirla en ventana propia.
- Arrastra una pestaña sobre la barra de título o de pestañas de otra ventana para unirla allí.
- **Vista dividida** (Ver ▸ Vista dividida, Ctrl+\\, o clic derecho en una pestaña ▸ Abrir en vista dividida): dos pestañas lado a lado; la que tiene el cursor es la actual.
- Reordenar arrastrando, fijar pestañas, cambiar el nombre (doble clic o F2) y cerrar con clic central.
- Con muchas pestañas, los nombres cortos se ven enteros y los largos se reparten el espacio por igual. Cuando ya no caben, la barra se desplaza con flechas o con la rueda. Al cerrar varias seguidas, las pestañas no cambian de tamaño hasta que el ratón sale de la barra.
- Las notas sin guardar se titulan solas con su primera línea, como en el Bloc de notas.
- Barra de título propia: `archivo — Inkling`. En Windows conserva Aero Snap y Snap Layouts.

**Nunca perder nada**
- Cada nota se escribe en disco ~400 ms después de la última tecla. La escritura es atómica y en segundo plano, aunque la nota nunca se haya guardado como archivo.
- Al cerrar la app, cerrar sesión o apagar, todo vuelve tal cual: ventanas, pestañas, cursor, scroll y zoom.
- Al cerrar una pestaña pregunta si hay cambios sin guardar. Si eliges «Guardar», abre Guardar como.
- Pestañas cerradas recuperables con Ctrl+Shift+T o Archivo ▸ Cerradas recientemente: 20 durante 7 días, configurable.
- **Historial de versiones** por nota (Ctrl+Shift+H): una copia cada 5 minutos de escritura y en cada guardado. «Mostrar qué cambió desde esta versión» marca en rojo y verde las líneas quitadas y añadidas desde entonces.
- Detecta cambios hechos por otros programas. Recarga sola si no tienes cambios; si los tienes, te pregunta.
- Si se va la luz justo después de crear una pestaña, su texto se recupera al volver a abrir.

**Más**
- Buscar con resaltado y salto (Ctrl+F, F3 / Shift+F3): mayúsculas, palabra completa y expresiones regulares.
- **Buscar en todas las pestañas** (Ctrl+Alt+F): busca en todas las notas abiertas, de todas las ventanas, y lleva a la coincidencia elegida.
- Reemplazar uno o todos (Ctrl+H).
- Ir a línea, duplicar, eliminar y mover líneas, ordenar, quitar repetidas, MAYÚSCULAS / minúsculas / Tipo Título.
- Fecha y hora con F5.
- Paleta de comandos (Ctrl+Shift+P), panel de esquema con los títulos, modo concentración, pantalla completa y siempre visible.
- **Escritura enfocada**: atenuar todo menos la frase o el párrafo actual, y desplazamiento de máquina de escribir (la línea que escribes queda en el centro). En Ver o en Preferencias ▸ Editor.
- El contador de palabras de la barra de estado muestra al pasar el ratón las palabras escritas en esta sesión, el tiempo de lectura, los caracteres sin espacios y las líneas.
- Zoom por pestaña: Ctrl+rueda, o arrastrar hacia arriba o abajo el indicador de zoom de la barra de estado (clic = 100 %).
- Texto centrado en una columna que crece con la ventana, o a todo el ancho desde el borde izquierdo y sin cortar las líneas (las largas se desplazan hacia los lados). Se cambia con el botón de la barra de estado junto a «Markdown» o en Ver ▸ Márgenes de lectura.
- Flecha arriba en la primera línea lleva al inicio del documento y flecha abajo en la última, al final (con Shift, selecciona).
- Codificaciones UTF-8 (con o sin BOM), UTF-16, ISO-8859-1 y ANSI, y saltos de línea LF, CRLF o CR. Se detectan y se respetan al guardar.
- Imprimir, exportar a PDF y **exportar a HTML** (una sola página con las imágenes incrustadas y estilo claro/oscuro), archivos recientes, mostrar en carpeta y copiar ruta.
- **Exportar con Pandoc** a Word, OpenDocument, EPUB, RTF, LaTeX y HTML, si [Pandoc](https://pandoc.org) está instalado.
- **Exportar e importar los ajustes** (Preferencias ▸ Avanzado) para llevarlos a otro equipo; no incluye los archivos recientes.
- 8 temas (claro, oscuro, papel, solarizado, menta, nórdico, atardecer, medianoche). En automático siguen el modo claro u oscuro del sistema y aceptan cualquier color de acento, o el del sistema.
- Preferencias completas: fuente, tamaño, interlineado, ancho máximo de lectura, atajos configurables, etc.
- Interfaz en español, inglés, portugués, francés, alemán e italiano. El idioma cambia al momento, sin reiniciar.
- Aviso discreto en la barra de título cuando sale una versión nueva (se puede desactivar en Preferencias ▸ General) y Ayuda ▸ Buscar actualizaciones. Con el instalador de Windows o el AppImage, «Actualizar ahora» descarga la versión nueva, comprueba su SHA-256 y la instala; Inkling se cierra un momento y vuelve a abrirse con las notas como estaban.
- Instancia única: abrir un archivo desde el explorador lo añade a la ventana abierta.

**Integración con el sistema**
- Los archivos que abres o guardas aparecen en los recientes del sistema: en Linux, en Dolphin, el menú de Plasma y las apps GTK (`recently-used.xbel`); en Windows, en Recientes y en la lista de saltos.
- Windows: clic derecho en el icono de la barra de tareas muestra los archivos recientes y «Nueva ventana».
- Si el equipo se reinicia o cierras sesión con Inkling abierto, vuelve a abrirse solo al entrar (Preferencias ▸ General). En Windows lo hace el propio sistema; en Linux, una entrada de autoarranque de un solo uso.
- «Nuevo ▸ Documento Markdown» en el Explorador de Windows y una plantilla en la carpeta Plantillas de Linux (Dolphin y Nautilus la ofrecen al crear un archivo).
- En Windows, Inkling aparece en Configuración ▸ Aplicaciones ▸ Aplicaciones predeterminadas, y el instalador puede abrir esa página para elegirlo para `.txt` y `.md`.
- Lanzador, instalador y ficha de la tienda de software en los seis idiomas.
- Modo portátil: un archivo `portable` junto al ejecutable hace que los datos se guarden ahí.

## Atajos principales

| Acción | Atajo |
|---|---|
| Nueva pestaña / ventana | Ctrl+N · Ctrl+Shift+N |
| Abrir · Guardar · Guardar como | Ctrl+O · Ctrl+S · Ctrl+Shift+S |
| Cerrar pestaña · Reabrir cerrada | Ctrl+W · Ctrl+Shift+T |
| Buscar · Siguiente · Anterior · Reemplazar | Ctrl+F · F3 · Shift+F3 · Ctrl+H |
| Buscar en todas las pestañas | Ctrl+Alt+F |
| Títulos 1–6 | Ctrl+1 … Ctrl+6 |
| Negrita · Cursiva · Tachado · Código · Enlace | Ctrl+B · Ctrl+I · Ctrl+Shift+X · Ctrl+E · Ctrl+K |
| Viñetas · Numerada · Tareas | Ctrl+Shift+8 · Ctrl+Shift+7 · Ctrl+Shift+9 |
| Duplicar pestaña · Duplicar línea · Eliminar línea · Mover línea | Ctrl+D · Ctrl+Shift+D · Ctrl+Shift+K · Alt+↑/↓ |
| Paleta · Esquema · Historial | Ctrl+Shift+P · Ctrl+Shift+O · Ctrl+Shift+H |
| Pestaña siguiente / anterior · Ir a pestaña N | Ctrl+Tab · Ctrl+Shift+Tab · Alt+1…9 |
| Zoom · Pantalla completa · Concentración | Ctrl+= / Ctrl+- / Ctrl+0 · F11 · Ctrl+Shift+F |
| Vista dividida · Varios cursores · Todas las apariciones | Ctrl+\\ · Ctrl+Alt+↑/↓ (o Alt+clic) · Ctrl+Shift+L |
| Selección en columna | Alt+arrastrar |
| Preferencias | Ctrl+, |

Todos se cambian en Preferencias ▸ Atajos de teclado.

## Compilar

### Linux

Dependencias: Qt ≥ 6.5 (`qt6-base`), CMake ≥ 3.21 (3.25 con Qt 6.12) y un compilador C++20. Hunspell es opcional y sirve para la ortografía.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/inkling
```

Para instalarlo en el sistema, con lanzador, icono y asociación de `.txt` y `.md`:

```bash
sudo cmake --install build
```

Formatos de distribución:
- **Arch / CachyOS:** `cd packaging/linux && makepkg -si`
- **AppImage** (casi cualquier distro; genéralo en la más antigua que quieras soportar, por ejemplo Ubuntu 22.04; `packaging/linux/container-deps.sh` prepara un contenedor `ubuntu:22.04`): `packaging/linux/build-appimage.sh`. Genera la de la arquitectura del equipo (x86_64 o aarch64). Con `VERSION=x.y.z` lleva la información de actualización para AppImageUpdate y AppImageLauncher.
- **Debian / Ubuntu (.deb)** y **Fedora (.rpm):** compila en esa distribución y ejecuta `cd build && cpack -G DEB` (o `-G RPM`); las dependencias salen de la propia distribución. El .deb de Debian 13 sirve también para Ubuntu 25.04 o posterior (hace falta Qt ≥ 6.8).
- **Flatpak:** `flatpak-builder --user --install --force-clean build-flatpak packaging/flatpak/io.github.amariless.Inkling.yml`
- **AUR (`inkling-bin`):** `packaging/aur/PKGBUILD` instala el AppImage publicado. Tras cada versión: cambia `pkgver`, ejecuta `updpkgsums` y `makepkg --printsrcinfo > .SRCINFO`, y súbelo al repositorio AUR.
- **winget:** `packaging/winget/make-manifests.sh X.Y.Z` escribe los manifiestos de una versión publicada (con sus SHA-256) para un *pull request* a `microsoft/winget-pkgs`.

Diccionarios para la ortografía: instala `hunspell-es_any` y `hunspell-en_us` (Arch) o `hunspell-es` y `hunspell-en-us` (Debian/Ubuntu). También puedes copiar archivos `.aff` y `.dic` en `~/.local/share/Inkling/dictionaries`. `packaging/fetch-dictionaries.sh <carpeta>` descarga los mismos que traen el AppImage y la versión de Windows.

### Windows 10/11

Requisitos: Qt 6.5+ para MSVC, Visual Studio 2022 Build Tools, CMake y Ninja. Abre un *x64 Native Tools PowerShell* y ejecuta:

```powershell
.\packaging\windows\build-windows.ps1 -QtDir C:\Qt\6.12.1\msvc2022_64
```

Para PCs con Windows en ARM (Snapdragon), desde un *x64_arm64 Cross Tools PowerShell* y con el Qt x64 instalado como anfitrión:

```powershell
.\packaging\windows\build-windows.ps1 -Arch arm64 -QtDir C:\Qt\6.12.1\msvc2022_arm64 -QtHostDir C:\Qt\6.12.1\msvc2022_64
```

El resultado es una carpeta portable en `dist\Inkling` y, si tienes Inno Setup, el instalador `dist\Inkling-Setup-*.exe`.

El flujo de `.github/workflows/build.yml` compila el AppImage y la versión de Windows en GitHub Actions y comprueba que no falten traducciones (`tools/check_translations.py`; `tools/add_translations.py` añade textos nuevos a los seis idiomas).

### Publicar una versión

Sube el número en `CMakeLists.txt`, `packaging/windows/inkling.iss`, `inkling.rc`, `PKGBUILD` y `inkling.metainfo.xml`, y crea una etiqueta con las notas de la versión:

```bash
git tag -a v1.0.1 -m "Notas de la versión" && git push origin v1.0.1
```

`.github/workflows/release.yml` compila el AppImage x86_64 y ARM64 (con su `.zsync`), el .deb, el .rpm, el paquete Flatpak, el instalador y el zip de Windows (x64 y ARM64), los deja en un borrador de versión de este repositorio y, si existe el secreto `RELEASES_TOKEN`, los publica en [Inkling-releases](https://github.com/Amariless/Inkling-releases), que es donde la app busca actualizaciones.

### Pruebas

```bash
cmake -S . -B build -DINKLING_TESTS=ON && cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```

## Dónde se guardan los datos

| | Linux | Windows |
|---|---|---|
| Preferencias | `~/.config/Inkling/settings.ini` | `%LOCALAPPDATA%\Inkling\settings.ini` |
| Sesión, cerradas e historial | `~/.local/share/Inkling/` | `%APPDATA%\Inkling\` |

## Arquitectura

| Archivo | Qué hace |
|---|---|
| `src/mdcodec.*` | Markdown ↔ `QTextDocument` (una línea = un bloque), sin dependencias externas |
| `src/textops.*` | Formato, listas, conversiones al escribir y operaciones de líneas |
| `src/editor.*` | `RichEditor` (QTextEdit) y `PlainEditor` (QPlainTextEdit, layout perezoso para archivos enormes) |
| `src/document.*` | Una nota: texto, archivo, codificación y saltos de línea |
| `src/images.*` | Carga de imágenes de las notas (rutas relativas, web, escalado) y guardado de las pegadas |
| `src/updates.*` | Busca versiones nuevas y se actualiza sola: instalador de Windows, AppImage, y paquetes .deb/.rpm (con la contraseña del sistema, vía pkexec). La AppImage se actualiza en segundo plano; `inkling --update` lo hace desde la terminal y `inkling --version` dice qué tipo de copia es |
| `src/session.*` | Escritor atómico en un hilo aparte, sesión, pestañas cerradas e historial |
| `src/app.*` | Ventanas, documentos, instancia única, vigilancia de archivos y temas |
| `src/mainwindow.*`, `header.*`, `tabbar.*` | Ventana sin marco, barra de título y pestañas desmontables |
| `src/winframe.*` | Integración nativa del marco en Windows (Snap, sombra, esquinas redondeadas) |

## Créditos

Icono de la aplicación: [Smashicons](https://www.flaticon.com/authors/smashicons) (Flaticon).

## Limitaciones conocidas

- **Wayland:** las aplicaciones no pueden colocar sus ventanas, así que una pestaña sacada a ventana propia aparece donde decida el compositor. Arrastrar y unir pestañas funciona igual. «Siempre visible» depende del compositor.
- El interlineado se guarda dentro del documento; cambiarlo en Preferencias reinicia el deshacer de las notas con formato abiertas.
- Solo se interpreta el Markdown que el editor puede mostrar. El HTML se conserva como texto, y los enlaces e imágenes con título (`[a](b "título")`) se muestran y se guardan tal cual, sin interpretarse.
- Los números de línea solo existen en texto plano; en Markdown cada renglón visible no siempre es una línea del archivo.
- Las fórmulas (`$…$`, `$$…$$`) y los diagramas Mermaid se conservan y se resaltan, pero no se dibujan: hacerlo exigiría incluir un motor web (KaTeX/Mermaid), que multiplicaría el tamaño y el consumo de memoria. Exportar con Pandoc sí convierte las fórmulas.
- En notas en árabe o hebreo, la casilla de las listas de tareas la dibuja Qt pegada al texto (un fallo de Qt con el texto de derecha a izquierda); las citas y las viñetas sí se colocan bien.
- La AppImage ARM64 lleva el ICU completo de Qt (unos 30 MB más que la x86_64), porque se compila por emulación y recortarlo tardaría demasiado. Y necesita glibc 2.39 o posterior (Ubuntu 24.04, Debian 13, Raspberry Pi OS basado en Debian 13): el Qt oficial para ARM64 se compiló en Ubuntu 24.04, así que la AppImage no puede compilarse en un sistema más antiguo.
