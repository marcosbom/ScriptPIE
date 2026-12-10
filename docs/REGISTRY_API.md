# Registry — Registro do Windows no BASIC

O Windows carrega `Registry.spx` automaticamente quando o projeto usa `Registry`. A extensão também pode ser declarada com `#Library "Registry.spx"`.

Use `Registry` diretamente, como `Files`. O caminho da chave começa pela raiz: `HKCU`, `HKLM`, `HKCR`, `HKU` ou `HKCC`. Os nomes completos `HKEY_CURRENT_USER`, `HKEY_LOCAL_MACHINE`, `HKEY_CLASSES_ROOT`, `HKEY_USERS` e `HKEY_CURRENT_CONFIG` também são aceitos. Exemplo: `HKCU\Software\ScriptPIE\Controle`. Em métodos de valor, passe `""` como nome para o valor padrão sem nome.

| Método | Resultado |
|---|---|
| `Registry.GetString(chave, nome [, padrao = ""] [, visao = 0])` | Lê um `REG_SZ` e retorna `String`, ou o padrão se ausente. Não grava. |
| `Registry.GetDword(chave, nome [, padrao = 0] [, visao = 0])` | Lê um `REG_DWORD` e retorna `Long`, ou o padrão se ausente. Não grava. |
| `Registry.GetOrCreateString(chave, nome, padrao [, visao = 0])` | Lê `REG_SZ` ou grava/retorna o padrão se ausente. |
| `Registry.GetOrCreateDword(chave, nome, padrao [, visao = 0])` | Lê `REG_DWORD` ou grava/retorna o padrão se ausente. |
| `Registry.SetString(chave, nome, valor [, visao = 0])` | Grava `REG_SZ`; retorna `True` no sucesso. |
| `Registry.SetDword(chave, nome, valor [, visao = 0])` | Grava `REG_DWORD`; retorna `True` no sucesso. |
| `Registry.KeyExists(chave [, visao = 0])` | Retorna `True` se a chave existir. |
| `Registry.ValueExists(chave, nome [, visao = 0])` | Retorna `True` se o valor existir, independentemente do tipo. |
| `Registry.DeleteValue(chave, nome [, visao = 0])` | Remove somente o valor selecionado; retorna `False` se não existir. |

`Set` e `GetOrCreate` podem criar a chave. `GetOrCreate` preserva valores existentes, inclusive `0` e `""`. Um valor de tipo diferente resulta em erro BASIC `13` em `Get` e `GetOrCreate`. Um `DWORD` cobre `0..4294967295` e é apresentado sem sinal em `Long`. `REG_SZ` usa as APIs Unicode do Windows e o retorno é convertido para a codificação do script. `SetString` não aceita NUL no texto.

O último argumento `visao` aceito em cada chamada é `0` para a visão nativa do ScriptPIE, `32` para a visão de 32 bits ou `64` para a de 64 bits. Onde o Windows compartilha a chave entre as visões, os mesmos dados ficam visíveis em ambas. As operações seguem as permissões da conta que executa o ScriptPIE; falhas de acesso geram erro BASIC `57`.

## Exemplo na aba Inicialização

```vb
Public Passos As Long
Public NomeControle As String

Dim Chave As String = "HKCU\Software\ScriptPIE\Controle"
Passos = Registry.GetOrCreateDword(Chave, "Passos", 1024)
NomeControle = Registry.GetOrCreateString(Chave, "Nome", "Controle padrão")
```

Os padrões são criados na primeira execução e preservados nas seguintes. Para trocar um valor, por exemplo: `Registry.SetDword(Chave, "Passos", 2048)`.
