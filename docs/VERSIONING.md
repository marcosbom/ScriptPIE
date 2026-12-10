# Regra de versionamento do ScriptPIE

O ScriptPIE usa o formato **`MAJOR.MINOR.PATCH`** mantido em uma única fonte da verdade: o arquivo [`VERSION`](../VERSION) na raiz do repositório.

---

## Regra oficial

| Componente | Quando sobe | Efeito nos outros dígitos |
|---|---|---|
| **`MAJOR`** | Mudança na linguagem ou na forma de trabalhar (sintaxe, escopos, formato de projeto, arquitetura da IDE/motor). | Zera `MINOR` e `PATCH` (`X.Y.Z → (X+1).0.0`). |
| **`MINOR`** | Adição de cada **objeto novo** de primeira classe (ex.: novo objeto integrado ou de dispositivo). | Zera `PATCH` (`X.Y.Z → X.(Y+1).0`). |
| **`PATCH`** | Cada **compilação** concluída com sucesso (`scripts/build.py`). | Sobe `+1` (`X.Y.Z → X.Y.(Z+1)`). |

### Comportamento automático do `PATCH` no build

- `scripts/build.py` verifica antes (`ninja -n`) se há alteração a compilar:
  - Se **não houver alteração**, não desperdiça um número de `PATCH`.
  - Se **houver alteração**, gera `build/generated/VersionGenerated.h` e `build/generated/ScriptPIE.rc` com `PATCH + 1`, compila e, **somente se a compilação terminar com sucesso**, grava o novo número em `VERSION`.
  - Se a compilação **falhar**, `VERSION` permanece intacto e os arquivos gerados são restaurados.
- Como apenas `src/Core/Version.cpp` e `build/generated/ScriptPIE.rc` dependem dos arquivos gerados, o incremento automático de `PATCH` **não** força recompilação do projeto inteiro.
- Flags opcionais em `scripts/build.py`:
  - `--no-bump`: compila sem incrementar o `PATCH`.
  - `--force-bump`: incrementa o `PATCH` mesmo sem alterações de código.

---

## Comandos de versão (`scripts/version.py`)

```powershell
# Consultar versão atual
C:\Python314\python.exe scripts\version.py

# Mudança de linguagem ou forma de trabalhar (MAJOR + 1, zera MINOR e PATCH)
C:\Python314\python.exe scripts\version.py major

# Novo objeto adicionado (MINOR + 1, zera PATCH)
C:\Python314\python.exe scripts\version.py minor

# Incremento manual de PATCH
C:\Python314\python.exe scripts\version.py patch

# Definir versão explícita
C:\Python314\python.exe scripts\version.py set 1.0.0
```

---

## Onde a versão aparece automaticamente

1. **Arquivo `VERSION`** na raiz e incluído na pasta/ZIP portátil.
2. **Linguagem e Watch**: `System.Version` (String somente leitura, ex.: `"1.0.1"`), também disponível em `Worker` e no Watch.
3. **Executável Windows (`ScriptPIE.exe`)**: metadados `VS_VERSION_INFO` (`FileVersion` / `ProductVersion` na aba *Detalhes* do Windows Explorer), `QApplication::applicationVersion()`, barra de título e log inicial da IDE.
4. **Pacotes de distribuição**: `scripts/package.py` e `scripts/check_portable.py` leem `VERSION` automaticamente para nomear `dist/ScriptPIE-<versao>-win-x64.zip`.
