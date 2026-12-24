# New UI Style Guide (open-stomp-firmware)

Invoca este archivo junto con la descripción del nuevo estilo visual (nombre + estética deseada). Sigue estas reglas para implementarlo con el **mínimo gasto de tokens** y sin romper los límites de memoria del firmware.

## 1. Arquitectura obligatoria
- **No** añadas renderizadores paralelos ni reactives rutas de dibujo de `ui.c`/`tuner_ui.c` (`#ifdef OPENSTOMP_CUSTOM_HOME` debe seguir descartándolas con `--gc-sections`).
- Implementa el nuevo estilo como una **variante visual (skin)** sobre el motor existente en `ui_home_custom.c` y `ui_custom_screens.c`, igual que `AEON`, `LOFI` y `Stock`.
- **No** modifiques estructura de pantallas, flujos de navegación, foco del encoder ni el splash (siempre el original de Open Stomp en `ui.c:ui_splash`).

## 2. Presupuesto y restricciones duras
- **`.res` (`RES`, XIP `0x600C0000`)**: máx `262,144 B`. El techo es fijo (`0x60100000` contiene tablas de fábrica).
- **`ITCM` (`app`)**: máx `258,048 B`, reservando `≥ 48 KB` para módulos de efectos.
- **Objetivo por estilo**: `≤ 0.5–1 KB` extra en `.res` reutilizando primitivas y fuentes existentes.
- **Compilación**: `-Wall -Wextra -Werror`, sin heap, sin libc, aritmética entera. No dejes variables/arrays `static const` sin usar.
- **Colocación**: helpers grandes/poco frecuentes en ITCM (`__attribute__((noinline))`, sin `UI_CUSTOM_FN`/`UI_CUSTOM_COLD`) si `.res` se acerca al límite.
- **Hardware**: `320×240` RGB565, sin PWM de backlight (el brillo se escala por software en `lcd.c`).

## 3. Reglas de layout inmutables
- **Barra superior**: `30 px` (`y=0..29`, centro visual `14.5`). Pills/botones `y=5, h=19`. Contenido principal empieza en `y ≥ 33` (`y=34` si el estilo usa sombra inferior).
- **Barra inferior (hint)**: `y=217..239` (`h=23`). Dice qué hace el encoder **ahora**, en palabras: `TURN: SELECT   PRESS: EDIT   HOME: BACK` (`cs_hint` en `ui_custom_snapshot.inc`); en Ajustes, la ayuda de la fila. Nunca una acción que el firmware no haga, ni un valor inventado.
- **Home de AEON y LOFI**: `≡`, `BPM`, `DSP XX%`, iconos BT/USB, batería. Escenas `S1..S4` centradas; engranaje solo si `perf_focus != 0`; `FS1`/`FS2` en `y=198, h=28`.
- **Home de BRUTAL, SOFT, GLASS y las que vengan** (`UI_CSTYLE_BRUTAL` en adelante): una sola, `render_polished_perf_home`; las bandas se calculan desde abajo y cada estilo solo cambia cajas y bloques.
- **Preset Name Size, Edited Mark, Footswitch Bar y DSP Load** valen para **todos** los estilos.
- **Mensajes y mantener pulsado**: una franja abajo (`ui_draw_strip`), sin oscurecer la pantalla. `fb_dim_screen()` solo detrás de un diálogo o del menú.
- **Selección**: `sel_edge(t)`; al editar, el fondo se rellena.
- **Legibilidad**: usa fuentes AA (`&font_small`, `&font_body`, `&font_title`); respeta `t->is_light` y `t->is_mono` para contraste (`ink_on_acc`).

- **Paletas**: veinte, diez oscuras y diez claras (`custom_themes`; se guardan por índice en `scheme`: las nuevas, al final). Contraste mínimo sobre `bg`, `surface` y `surface2`: `text` 7:1; `muted`, `accent`, `amber`, `green` y `red` 4.5:1; `dim` (apagado) 3:1 sobre `bg` y `surface`. Los colores de bloque (`block_cats`, `block_cats_light`) cumplen 4.5:1 y se distinguen entre sí.
- **Textos**: escribe los literales en mayúsculas y pásalos por `ui_case()`: BRUTAL, SOFT y GLASS los muestran en minúscula con inicial, los demás tal cual. Fuente AA en esos tres.
- **Split**: las filas se recorren desde la cadena; pulsar Split abre sus parámetros. No hay vista aparte.
- **Vista Live** (`render_live_view`): común a los seis estilos.
- **Gestos** (iguales en todos los estilos): HOME, un paso atrás, y mantenido 0,5 s, a Home; SAVE pregunta, y mantenido 0,6 s, guardado rápido (confirma con Yes / No); en el Tiny, encoder 0,5 s atrás y 1,2 s Home, y encoder + footswitch derecho, guardado rápido.

## 4. Puntos exactos a editar (y nada más)
1. `firmware/ui/ui_home_custom.h`
   - Añadir `UI_CSTYLE_<NOMBRE>` con el siguiente ID libre antes de `UI_CSTYLE_COUNT` e incrementar el contador. Los IDs existentes se guardan en la configuración del pedal.
2. `firmware/apps/v7-ui/main.c`
   - Añadir etiqueta corta en `lab_ui_style()` (`nm[UI_CSTYLE_COUNT]`) y su id en `style_rows`, en el orden de la lista.
   - Actualizar texto de ayuda en `h_look` (`"UI style: ..."`).
   *(El rango `UI_CSTYLE_COUNT - 1` en `g_look`/`prefs` se actualiza solo.)*
3. `firmware/ui/ui_home_custom.c` (concentrar aquí el 90% del estilo)
   - `fb_fill_rrect` / `fb_draw_rrect`: radio de esquina del estilo.
   - `fb_card_box`: borde (`thick`), sombra opcional (vigilar `rh`/`pitch` en listas) o modo sin borde (`Stock`).
   - `draw_top_bar_frame`: borde/sombra inferior de la barra de 30 px.
   - `draw_hero_line`: estilo de tipografía del nombre del preset en Home.
   - `ui_render_performance_home` (bloques lineales / `S1..S4`), `draw_perf_split_strip`, `draw_block_tile`, `draw_inspector_block`: look de bloques activos vs bypass.
   - `fb_scanlines`: solo si el estilo es CRT/retro oscuro (`!t->is_light`).
4. `firmware/ui/ui_custom_screens.c` (solo si el estilo requiere cambios específicos)
   - `draw_bar_pct`: barras lisas vs segmentadas.
   - `render_rows_screen`: altura `rh` si el estilo añade sombra `(+x,+y)`.
   - `ui_render_screen` / `ui_render_tuner`: efectos globales (ej. scanlines).

## 5. Flujo eficiente (mínimo gasto de tokens)
1. **Propuesta breve** (máx. 8 líneas) si el usuario no pidió implementar directamente: radios, bordes, sombras, bloques activo/bypass, barras, tipografía hero, y confirmación de que no rompe layout.
2. **Edición mínima**: leer solo los rangos indicados en §4 (no volcar ficheros enteros).
3. **Compilación y empaquetado** (sin `ui_preview` salvo que el usuario lo pida):
   ```bash
   rm -f firmware/build/drivers/ui_home_custom.o firmware/build/drivers/ui_custom_screens.o firmware/build/drivers/ui_home_custom_adapter.o firmware/build/apps/v7-ui/main.o && \
   make --no-print-directory -C firmware CUSTOM_HOME=1 build/v7-ui.bin && \
   python3 -I tools/mkupdate.py solo firmware/build/v7-ui.bin -o firmware/build/open-stomp-custom-styles.bin
   ```
4. **Reporte final**: binario DFU `solo` (`firmware/build/open-stomp-custom-styles.bin`, nunca `v7-ui.bin`), uso exacto de `app` y `resources`, y resumen de 3–5 líneas de qué cambió visualmente.

## 6. Estilos actuales (referencia rápida)
| ID | Nombre | Rasgos clave |
|---|---|---|
| `0` | `AEON` | Moderno, bordes 1 px `t->border`/`b->color`, `r=4..5`, hero bitmap, barras lisas |
| `1` | `LOFI` | 8-bit/Safari Audio, `r>=4`, sombra sólida `(+2,+2)`, bloques sólidos + dither bypass, barras segmentadas, scanlines oscuros |
| `2` | `Stock` | Estilo Open Stomp (`ui_rbox`), `r=6`, sin borde en cards sin foco (solo anillo `2 px`), barra superior plana, hero AA, franja superior de color 2–3 px en bloques activos |
| `3` | `BRUTAL` | Cuadrícula, esquinas rectas y bordes marcados |
| `4` | `SOFT` | Tarjetas redondeadas y acentos suaves |
| `5` | `GLASS` | Fondos y paneles translúcidos |

## 7. Plantilla de invocación
```text
@firmware/ui/NEW_STYLE_GUIDE.md
Crea un nuevo estilo llamado "<NOMBRE>":
- Estética/referencia: ...
- Esquinas / bordes / sombras: ...
- Bloques activos vs bypass: ...
- Barras / tipografía hero / efectos: ...
- ¿Compilar .bin al terminar?: sí / no
```
