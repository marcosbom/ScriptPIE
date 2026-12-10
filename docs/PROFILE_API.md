# Objeto `Profile` — perfis INI em CP1252 com CRLF

Use a instância padrão `Profile`, declare `Dim Cfg As New Profile` para trabalhar com outro INI, ou crie o objeto mais tarde com `Dim Cfg As Profile` seguido por `Set Cfg = New Profile`. O formato é estritamente textual **Windows-1252 (CP1252), CRLF e sem BOM**, sem operações binárias.

```vb
Dim Cfg As New Profile
Cfg.File = Files.AppPath & "perfil.ini"
Cfg.AutoSave = False

Passos = Cfg.GetOrCreateLong("Controle", "Passos", 1024)
Ganho  = Cfg.GetOrCreateDouble("Controle", "Ganho", 1.25)
Ativo  = Cfg.GetOrCreateBoolean("Controle", "Ativo", True)
Nome   = Cfg.GetOrCreateString("Controle", "Nome", "Controle padrão")

If Cfg.Dirty Then Cfg.Save()
```

## Migração de scripts antigos

As funções globais `GetProfile` e `WriteProfile` foram removidas. Atribua o caminho ao objeto `Profile` (ou use uma instância independente) e troque as chamadas:

```vb
Profile.File = Caminho
Texto = Profile.GetOrCreateString("Secao", "Chave", "Padrao")
Ok = Profile.SetString("Secao", "Chave", "Novo valor")
```

`GetOrCreateString` mantém a criação do padrão quando falta a chave. Se a intenção for só ler, use `GetString`, que não escreve no arquivo. Por padrão, `AutoSave` já está ligado. O exemplo `examples/Configuracao_INI.spie` mostra a migração na aba Inicialização.

## Propriedades

| Propriedade | Tipo | Acesso | Contrato |
|---|---|---|---|
| `File` | `String` | Leitura/Escrita | Caminho absoluto do arquivo INI. Atribuir carrega e valida o arquivo se existir (de forma atômica: falhas preservam o estado anterior) ou inicia vazio se ainda não existir no disco. Atribuir `""` limpa o estado. |
| `AutoSave` | `Boolean` | Leitura/Escrita | Padrão `True`. Quando `True`, alterações em `Set*`, `GetOrCreate*` (quando a chave falta), `DeleteKey` e `DeleteSection` gravam imediatamente no disco de forma atômica. Com `False`, alterações ficam em memória até `Save()`. |
| `Dirty` | `Boolean` | Somente leitura | `True` quando há alterações em memória ainda não salvas no disco. |
| `Exists` | `Boolean` | Somente leitura | `True` quando `File` está configurado e o arquivo regular existe no disco. |

## Métodos

| Método | Contrato |
|---|---|
| `Reload() As Boolean` | Recarrega o arquivo do disco, descartando alterações não salvas. Retorna `True` se existir; `False` (e buffer vazio) se ainda não existir. |
| `Save() As Boolean` | Grava o conteúdo atual em CP1252 + CRLF no arquivo configurado, de forma atômica, e limpa `Dirty`. |
| `Close() As Boolean` | Limpa `File`, buffer em memória e `Dirty`, preservando `AutoSave`. |
| `GetString(Secao, Chave [, Padrao = ""]) As String` | Leitura pura. Retorna o valor exato da chave (preservando espaços/aspas/`=`/vazio) ou `Padrao` se ausente, sem modificar o arquivo. |
| `GetLong(Secao, Chave [, Padrao = 0]) As Long` | Leitura pura de inteiro decimal de 64 bits com sinal (ignora espaços/tabs externos). Valor malformado gera erro `13`; overflow gera `6`. |
| `GetDouble(Secao, Chave [, Padrao = 0]) As Double` | Leitura pura de número decimal estrito com ponto `.` (e expoente opcional). Erro `13` em formato inválido; `6` em overflow. |
| `GetBoolean(Secao, Chave [, Padrao = False]) As Boolean` | Leitura pura aceitando `True`/`1` ou `False`/`0` (sem distinção de caixa). Outro valor gera erro `13`. |
| `GetOrCreateString/Long/Double/Boolean(Secao, Chave, Padrao)` | Retorna o valor existente (inclusive String vazia) ou grava e retorna `Padrao` se a chave estiver ausente. Um valor existente malformado gera erro sem sobrescrever o arquivo. |
| `SetString/Long/Double/Boolean(Secao, Chave, Valor) As Boolean` | Insere ou atualiza a chave, criando a seção e o arquivo quando necessário, preservando comentários (`;` e `#`), ordem e demais linhas. |
| `HasSection(Secao) As Boolean` / `HasKey(Secao, Chave) As Boolean` | Verifica existência de seção ou chave sem distinção de caixa em CP1252. |
| `Sections() As String()` / `Keys(Secao) As String()` | Retornam arrays base 0 com nomes únicos (grafia original) na ordem de primeira aparição. |
| `DeleteKey(Secao, Chave) As Boolean` | Remove todas as ocorrências da chave na seção. Retorna `True` se removeu. |
| `DeleteSection(Secao) As Boolean` | Remove a seção e suas linhas. Retorna `True` se removeu. |

## Regras e limites

- Chamar operações de leitura/escrita sem `File` configurado gera erro `52` (`BadHandle`).
- Arquivos com BOM (UTF-8/UTF-16) ou byte NUL, ou gravação de caracteres fora de CP1252, geram erro `1005`.
- Seções não aceitam `[`, `]`, CR, LF, NUL ou nome vazio; chaves não aceitam `=`, `[`, `]`, CR, LF, NUL, nome vazio nem `;`/`#` inicial (erro `5`).
- O limite do arquivo INI é de **1 MiB** (erro `14`), e há limite de **64** instâncias `Profile` simultâneas (erro `1003`).
- Em `AutoSave = True`, uma falha de disco ao gravar (ex.: pasta pai inexistente) gera erro `57` e **preserva o estado em memória anterior**, sem divergência entre memória e disco.
