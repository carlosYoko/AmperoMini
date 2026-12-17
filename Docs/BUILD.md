# Build GNU experimental

Fork no oficial, no respaldado ni mantenido por Hotone. El candidato GNU limpio aún no se ha probado en una pedalera; las correcciones se comprobaron en builds de diagnóstico.

## Fuentes y dependencias

- Base oficial: [`0bed647`](https://github.com/hotonelabs/AmperoMini/commit/0bed647f6ffe73e432c6f9943b2d6a2b98285483).
- Adaptaciones GNU: [`746ec3b`](https://github.com/maestun/AmperoMini/commit/746ec3bb4808024b95d112fa2260dc7088affc60) de `maestun/feat/posix-build`. Se importó su delta técnico (`16c03c4` en este fork), no su documentación ni sus ramas funcionales. No incluye nuevos efectos, MIDI ampliado, snapshots ni la optimización posterior `fast_mem.S`.
- Ubuntu 24.04 `linux/amd64`, digest y versiones de paquetes fijados en [`Tools/Dockerfile.gnu`](../Tools/Dockerfile.gnu): GCC 13.2.1, GNU Binutils 2.42, newlib 4.4.0, GNU Make 4.3 y Python 3.12.3.

Las tres bibliotecas son idénticas a las de la base oficial y maestun. El Makefile conserva los archivos originales `.lib` y genera las copias normalizadas en `Build/gcc/libs/`.

| Archivo | SHA-256 |
| --- | --- |
| `Components/Tuner/tunerlib3.lib` | `4400b7d44c912c87f4c0b4971594385148163853a3003248cdf7e36c12cf3c57` |
| `SDK/CMSIS/Lib/ARM/arm_cortexM7lfsp_math.lib` | `51e3dfd1bb9a6c7e0d21c844b25ede36a345635da5ec409e639a5f606a15be74` |
| `SDK/middleware/emwin/emWin_library/emWin_M4F.lib` | `8775ff2ae296e400bcb17a3fa2676e18399c2dccb886dc00f5dd195b5e82d3c5` |

## Compilar y empaquetar

Desde la raíz, en Bash (incluido Git Bash):

```bash
set -o pipefail
docker build --platform linux/amd64 -t ampero-mini-gnu:noble - < Tools/Dockerfile.gnu
git archive HEAD | MSYS_NO_PATHCONV=1 docker run --pull=never --network none \
    --cap-drop ALL --security-opt no-new-privileges -w /src -i \
    --name ampero-mini-gnu-build ampero-mini-gnu:noble bash -euc '
  tar --no-same-owner -xf -
  make -j"$(nproc)" dsp mcu
  make test
  make pack PACK_ARGS="--version B2.2.8 --output /tmp/AmperoMini-GNU-Candidate-B2.2.8.bin"
'
```

`git archive HEAD` toma solo archivos comprometidos. El empaquetador refresca `Tools/Bin/Main{MCU,DSP}.bin` dentro del contenedor, no en el clon. Los ELF y mapas quedan allí en `Main{MCU,DSP}/Project/Build/gcc/`. El contenedor queda detenido con el paquete; para repetir, usa otro nombre o elimina tu contenedor de build anterior.

## Validación de la base

Ambos núcleos compilaron y enlazaron, y pasaron los tres tests del empaquetador. El paquete experimental `B2.2` de 7 601 524 bytes dio el mismo SHA-256 que el paquete generado por separado desde `746ec3b` con las mismas herramientas y argumentos: `140a67784a396b47930a6b42b06e29177e7b3e149b68eef6aab3fac268b7691e`. Se comprobaron la cabecera `FRMW`, su checksum, la tabla de segmentos y el contenido frente a los binarios y recursos usados en el build. Esa comparación es de la base original, no del candidato con correcciones. No se publicó el binario.

## Validación en la pedalera

- `B2.2`: arrancó, pero el medidor de salida no se movía y no había audio. El firmware oficial V2.2 restauró la salida.
- `B2.2.4`: la traza situó la pérdida de señal en CAB. La multiplicación compleja recibía 256 flotantes como si fueran 256 bins complejos y escribía fuera del búfer. Con el conteo corregido a 128 bins, el usuario confirmó que `B2.2.5` recuperó el audio.
- `B2.2.6`: cambiar la función de bypass no resolvió la pantalla negra; ese cambio no se incorpora al candidato. `B2.2.7` parte de `B2.2.5` y usa almacenamiento válido para `WM_MESSAGE` en la edición de presets, tomando solo el cambio relevante de [maestun `b58e033`](https://github.com/maestun/AmperoMini/commit/b58e033c13d636e0e4341528ba8f796757a8d768). El usuario confirmó que volvió a poder conmutar bloques.
- `B2.2.8`: candidato con ambas correcciones, sin las trazas ni el panel de diagnóstico. Pendiente comprobar arranque, audio, carga del mismo preset y conmutación desde la pantalla sin guardar. No equivale a una validación de todos los presets ni controles.

- `B2.2.9` (`adcc0e0`): el usuario confirmó en la pedalera que funciona el audio, se puede apagar y encender el CAB desde la pantalla y `Global → Metronome → Back` funciona. El panel está vacío: todavía no genera clic. Esta prueba fue directamente con `B2.2.9`; no se instaló `B2.2.8` por separado.

- **General → Pantalla:** el despachador táctil de General escribía a través de un `WM_MESSAGE *` estático nulo antes de enviar el gesto a emWin. Ahora usa un mensaje local inicializado y sólo lo envía a la ventana activa. `python3 Tools/tests/check_global_touch.py` (con un compilador C nativo) prueba los tres controles de Pantalla, los límites del arrastre y el caso de ventana inactiva con UBSan. Queda por comprobar en la pedalera: cambiar varias veces modo de pantalla, idioma y tema, sin pantalla negra, y regresar a Practice Lab en ES/EN.

Para el nuevo metrónomo, consulta los [controles y la prueba del motor de audio](METRONOME.md).

Antes de distribuir un binario: conservar la [licencia no comercial de Hotone](../LICENSE) y los avisos aplicables, identificar cambios y facilitar la fuente correspondiente. Verificar los términos de redistribución aplicables a las bibliotecas enlazadas; en particular, el aviso de emWin 5.38 remite a términos de NXP y no basta por sí solo para confirmar que este binario se pueda redistribuir.
