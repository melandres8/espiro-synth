# Espiro

Sintetizador de bolsillo para la **M5Stack Cardputer-Adv**. Las notas se deslizan de una a otra y cada sonido dibuja su propio espirógrafo en la pantalla.

[![Espiro en una Cardputer-Adv en 3D: las teclas se encienden, la pantalla dibuja figuras y el fondo cambia con cada sonido](docs/espiro.gif)](docs/espiro.mp4)

[Ver el video con sonido](docs/espiro.mp4) (40 segundos). Es una simulación: el aparato es un modelo 3D, pero la pantalla y el sonido salen del código de Espiro. La canción se grabó por capas: el bajo, los acordes y la batería también son sonidos de Espiro, mezclados en el ordenador.

*Pocket synth for the M5Stack Cardputer-Adv: gliding notes, 24 built-in sounds, 8 editable slots and WAV loading from microSD. The on-screen text is in Spanish.*

- 24 sonidos de fábrica y 8 huecos para crear los tuyos
- Carga de WAV desde la microSD
- Glide en cuatro pasos y armonía automática de dos o tres voces
- Efectos al inclinar el aparato
- Editor para una melodía de hasta 128 notas, que se guarda sola

## Instalar

Descarga los archivos desde [Releases](https://github.com/melandres8/espiro-synth/releases).

### Con M5Launcher (recomendado)

1. Copia `Espiro.bin` a la carpeta `/apps/` de una microSD en FAT32.
2. Enciende la Cardputer, pulsa una tecla para abrir el menú de [Launcher](https://github.com/bmorcelli/Launcher) y entra en `SD`, `apps`, `Espiro`, `Install`.

¿Sin lector de tarjetas? En Launcher, entra en `WUI`, conéctalo a tu Wi-Fi y abre `http://launcher.local` en el ordenador. Sube `Espiro.bin` a la carpeta `apps` y sigue desde el paso 2.

### Por USB, sin Launcher

> **Atención:** esto reemplaza todo lo que hay instalado, incluido Launcher, y borra los ajustes guardados. Haz antes una copia de la memoria.

Necesitas [uv](https://docs.astral.sh/uv/). Cambia `PUERTO` por el tuyo (`/dev/cu.usbmodem…` en Mac, `/dev/ttyACM0` en Linux, `COM3` en Windows).

```sh
uvx esptool --port PUERTO read-flash 0 0x800000 copia.bin
uvx esptool --chip esp32s3 --port PUERTO write-flash 0x0 Espiro-USB-completo.bin
```

Para volver a lo que tenías:

```sh
uvx esptool --chip esp32s3 --port PUERTO write-flash 0x0 copia.bin
```

Si no aparece el puerto, apaga la Cardputer, mantén pulsado `G0` y conecta el cable.

## Teclas

| Tecla | Qué hace |
|---|---|
| `A S D F G H J K L` | Notas naturales, desde Do |
| `W E T Y U O P` | Sostenidos |
| `1` a `8` | Elegir sonido del banco |
| `,` `/` | Sonido anterior y siguiente |
| `B` | Cambiar de banco |
| `Z` `X` | Bajar y subir octava |
| `-` `=` | Volumen |
| `;` `.` | Brillo del sonido |
| `Q` | Glide: no, corto, medio, largo. Con «no» puedes tocar acordes |
| `M` | Armonía: no, dúo, trío |
| `V` | Activar o apagar los efectos al inclinar |
| `R` | Crear o editar un sonido |
| `Espacio` | Reproducir o parar la melodía |
| `Enter` | Abrir o cerrar el editor de melodías |

**En el editor de melodías:** toca para escribir. `N` pausa, `,` `/` mover el cursor, `;` `.` duración, `9` `0` tempo, `Del` borrar, `C` dos veces vaciar.

**En el editor de sonidos:** `;` `.` elegir ajuste, `,` `/` cambiarlo, `Enter` cargar un WAV, `C` dos veces borrar el sonido, `R` guardar y salir. Si editas un sonido de fábrica, se crea una copia en el banco 4.

## Usar tus WAV

- Ponlos en `/sonidos` o en la raíz de la microSD. Se muestran hasta 32, con nombres de menos de 55 caracteres.
- Formato PCM de 8, 16 o 24 bits, mono o estéreo.
- Son para sonidos cortos. Un WAV de 44,1 kHz cabe entero hasta unos 3 segundos, o menos si falta memoria. Si es más largo, solo se cargan los primeros 1,5 segundos.
- Deja la tarjeta puesta: el WAV se vuelve a leer al elegir el sonido.

## Compatibilidad

Hecho para la Cardputer-Adv. En la Cardputer original y la v1.1 no está probado, y sin sensor de movimiento no hay efectos al inclinar.

## Compilar

Con [PlatformIO](https://platformio.org/):

```sh
pio run               # compila
pio run -t upload     # instala por USB; también reemplaza lo que haya
```

## Créditos y licencia

El código de Espiro usa la licencia [MIT](LICENSE). Las bibliotecas que incluye el firmware tienen las suyas: están en [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).

La idea de tocar deslizando notas en una Cardputer viene de [GLIDE](https://github.com/CHARL3X/GLIDE-Synth-Cardputer-ADV), de CHARL3X. Espiro es un proyecto independiente, sin su código ni sus sonidos y sin relación con su autor.
