# Hamoopi no RetroArch

O core libretro reutiliza a versão SDL3 do Hamoopi. O frontend recebe vídeo de 640 × 480 a 60 Hz, áudio PCM estéreo a 44.100 Hz e os controles de duas portas RetroPad.

Nas releases do GitHub, os arquivos `HAMOOPI-libretro-*-Release.zip` trazem o core e os assets para Linux x64, macOS arm64 e Windows x64. Baixe o ZIP que corresponde ao seu RetroArch.

## Consoles

Os builds de Nintendo Switch, PlayStation 4 e PlayStation 5 também geram um core estático. Cada ZIP de console traz `cores/hamoopi_libretro.a` e os assets em `system/hamoopi/`.

| Console | Comando | Pacote local |
| --- | --- | --- |
| Nintendo Switch | `make -C platforms/switch compile` | `build-switch/libretro/` |
| PlayStation 4 | `make -C platforms/ps4 compile` | `build-ps4/libretro/` |
| PlayStation 5 | `make -C platforms/ps5 compile` | `build-ps5/libretro/` |

Para compilar apenas o core em um build já configurado com o toolchain do console e `-DHAMOOPI_LIBRETRO=ON`, use o alvo CMake `hamoopi_libretro`.

O arquivo `.a` inclui o jogo, SDL3 e as demais bibliotecas compiladas no projeto. Vincule-o a um frontend compilado com o SDK do console, junto com as bibliotecas de sistema exigidas pelo SDK e pelo backend SDL3. No Switch, o RetroArch espera esse arquivo com o nome `libretro_libnx.a` no diretório de compilação. Copie também `system/hamoopi/` para o diretório de sistema do frontend. [Compilação do RetroArch para Switch](https://docs.libretro.com/development/retroarch/compilation/switch-libnx/)

Os ports de Mega Drive, Super Nintendo e Neo Geo distribuem ROMs para seus respectivos cores de emulação.

## Build

Na raiz do projeto, com as mesmas dependências da versão SDL3, execute o build nativo.

```sh
make -C platforms/libretro
```

Para compilar e abrir o Hamoopi diretamente no RetroArch, execute:

```sh
make -C platforms/libretro run
```

O alvo `run` carrega o core e os assets do pacote local. Use `RETROARCH=/caminho/para/retroarch` se o executável estiver em outro local.

A pasta `platforms/libretro/out` tem os arquivos para instalação manual nos diretórios correspondentes do RetroArch.

| Arquivo do pacote | Diretório nas configurações do RetroArch |
| --- | --- |
| `cores/hamoopi_libretro.dylib`, `.so` ou `.dll` | Cores |
| `info/hamoopi_libretro.info` | Core Info |
| `system/hamoopi/` com `SETUP.lua` e `data/` | System/BIOS |

Em **Load Core**, selecione **Hamoopi**. Em seguida, escolha **Start Core**. Pressione **Start** para passar pelas telas iniciais. Use **Start** no primeiro controle para entrar em **Versus**. Cada jogador escolhe seu personagem com um botão de ataque. O direcional controla o movimento e **B**, **A**, **Y**, **X**, **L** e **R** mapeiam para os seis ataques.

O protótipo roda a 60 quadros por segundo. A câmera lenta de fim de round da versão SDL e os save states ainda estão pendentes.

Para rodar o teste automatizado que joga uma partida de teste via API, incluindo reset e recarga do core, use o CTest.

```sh
cmake --build build-libretro --config Release --target HAMOOPI_LIBRETRO_TEST
ctest --test-dir build-libretro -C Release -R '^libretro_smoke$' --output-on-failure
```
