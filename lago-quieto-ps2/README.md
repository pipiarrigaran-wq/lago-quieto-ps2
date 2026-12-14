# Lago Quieto — port para PlayStation 2

Aventura narrativa de decisiones (dos hermanos, una cabaña junto al lago, cinco finales posibles).
Port del juego web a PS2 con motor propio en C (gsKit + libpad + audsrv) y mando DualShock 2.

> **Estado honesto:** la lógica del juego (guion, decisiones, los 5 finales, interfaz) está probada
> en Linux con un bot que lo juega completo. El código de PS2 se escribió contra las cabeceras reales
> del SDK, pero **no se probó en un PCSX2 ni en una consola real**. Si algo falla al primer arranque
> (pantalla negra, sin sonido), mirá la sección "Si algo no anda".

## Controles (DualShock 2)

| Control | Acción |
|---|---|
| Stick izquierdo / cruceta ◀ ▶ | Caminar; ▲ ▼ para elegir en menús y decisiones |
| ✕ | Interactuar, avanzar el diálogo, confirmar |
| ○ | Avanzar el diálogo / interactuar |
| △ | Abrir el cuaderno (afuera) · elegir opción 1 en una decisión |
| ○ | Elegir opción 2 en una decisión |
| □ | Elegir opción 3 en una decisión · mantener para texto rápido |
| L1 / R1 | Página anterior / siguiente del cuaderno |
| Stick derecho | Mirar un poco a los costados |
| START | Pausa |

La pantalla "Controles" del juego (título o pausa) dibuja el mando con una línea hacia cada botón y stick.

## Compilar

Con el toolchain [ps2dev](https://github.com/ps2dev/ps2dev) instalado (`PS2DEV`, `PS2SDK`, `GSKIT`):

```sh
make            # genera LAGOQUIETO.ELF
tools/make_iso.sh LAGOQUIETO.ELF LagoQuieto.iso   # necesita xorriso (o mkisofs/genisoimage)
```

O sin instalar nada: subí esta carpeta a un repositorio de GitHub. El workflow
`.github/workflows/build.yml` compila con la imagen `ps2dev/ps2dev` y deja `LagoQuieto.iso` y el ELF
como artefactos de la ejecución (pestaña *Actions*).

## Ejecutar

- **PCSX2:** *Sistema → Arrancar ISO* con `LagoQuieto.iso` (hace falta una BIOS de PS2 propia),
  o *Arrancar ELF* con `LAGOQUIETO.ELF`. Asigná un DualShock 2 al puerto 1 para tener los sticks.
- **PS2 real:** copiá el ISO a un USB/HDD/SMB para Open PS2 Loader (OPL), o ejecutá el
  `LAGOQUIETO.ELF` directamente desde uLaunchELF / un USB. Necesita una consola con forma de
  ejecutar homebrew.
- Detecta NTSC (640×448) o PAL (640×512) sola. Audio 22 kHz mono mezclado por software.

## Contenido

```
src/game.c         lógica y dibujo (independiente de la plataforma)
src/main_ps2.c     plataforma PS2 (video, mando, audio)
src/main_test.c    plataforma de pruebas en Linux (bot que juega los 5 finales)
src/main_preview.c vista previa por software (genera capturas PPM)
story/story.txt    guion completo; tools/gen_script.py lo compila a src/script_data.c
assets/            texturas (8 bits con paleta, ya exportadas) y audio
tools/             exportadores (export_assets.py, make_audio.py) y make_iso.sh
```

Probar la lógica en Linux (sin consola):

```sh
gcc -O1 -o lq_test src/main_test.c src/game.c src/mixer.c src/script_data.c src/texts.c -lm
./lq_test 1        # semilla 1; imprime el final alcanzado
```

## Si algo no anda

- **Pantalla negra:** probá `LAGOQUIETO.ELF` directo (sin ISO) para separar problemas del ISO.
- **Sin sonido:** el audio usa `rom0:LIBSD` y `audsrv.irx` embebido; revisá que la BIOS tenga LIBSD.
- **El mando no responde:** el juego pide modo DualShock bloqueado en el puerto 1, ranura 1.
- **Memoria:** el ELF pesa ~13 MB y carga las texturas de cada acto al entrar en él.
