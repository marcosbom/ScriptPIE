# Bibliotecas distribuídas

## Qt 6.8.3 — Qt Core, Gui, Widgets e Svg

Copyright The Qt Company Ltd. e contribuidores. Bibliotecas compartilhadas, utilizadas sob LGPL-3.0. As bibliotecas Qt originais podem ser substituídas por versões binariamente compatíveis, preservando os arquivos e a estrutura de plugins.

Código-fonte correspondente e licenças:
- https://download.qt.io/archive/qt/6.8/6.8.3/submodules/qtbase-everywhere-src-6.8.3.tar.xz
- https://download.qt.io/archive/qt/6.8/6.8.3/submodules/qtsvg-everywhere-src-6.8.3.tar.xz
- https://code.qt.io/cgit/qt/qtbase.git/tree/LICENSES?h=v6.8.3
- https://code.qt.io/cgit/qt/qtbase.git/tree/src/3rdparty?h=v6.8.3

Os metadados SPDX do kit Qt estão incluídos em `licenses/qt-sbom/`. Os textos de GPL e LGPL acompanham esta distribuição em `licenses/`.

## SDL 3.4.20

Copyright Sam Lantinga e contribuidores. Licença zlib, incluída em `licenses/SDL3.txt`.

Código-fonte: https://github.com/libsdl-org/SDL/releases/tag/release-3.4.20

## dyncall 1.4

Copyright Daniel Adler, Tassilo Philipp e contribuidores. Biblioteca de chamadas dinâmicas compilada estaticamente para a ABI Win64, sob licença permissiva ISC-style. Aviso integral em licenses/dyncall.txt. Não acrescenta uma DLL de runtime à distribuição.

Fonte: https://dyncall.org/r1.4/dyncall-1.4.zip
SHA256: 877d62fe1beb41e21c9518144065074b35331aeeee303d6452e2482a5cb6500e
Download reproduzível: scripts/bootstrap_dyncall.py, com verificação do checksum publicado pelo projeto.

## MinGW-w64 / GCC 13.1 — bibliotecas de runtime

`libgcc_s_seh-1.dll`, `libstdc++-6.dll` e `libwinpthread-1.dll` acompanham o aplicativo. As bibliotecas GCC utilizam GPL com GCC Runtime Library Exception; os componentes MinGW-w64 possuem suas licenças próprias. Os avisos disponíveis no kit acompanham `licenses/mingw/`.

- https://gcc.gnu.org/onlinedocs/libstdc++/manual/license.html
- https://www.mingw-w64.org/license/

## Pacote opcional Speech (add-on separado)

Quando o pacote opcional `Speech` é adicionado à pasta `Library/`:
- **sherpa-onnx** (Apache-2.0) e **ONNX Runtime** (MIT)
- **Vosk** (Apache-2.0)
- **Modelos Piper** (`pt_BR-faber-medium` e `en_US-lessac-medium`, MIT) e **espeak-ng** (embutido no sherpa-onnx, GPL-3.0)

## Licença do ScriptPIE

O código-fonte próprio do ScriptPIE (IDE e Runtime) é distribuído sob a **Licença MIT** (veja o arquivo `LICENSE` na raiz do projeto).
