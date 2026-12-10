# Json — documentos de configuração e intercâmbio

Use o objeto integrado `Json` ou declare `Dim Dados As New Json` para um documento independente. Um documento novo começa com `{}`.

```vb
Dim Dados As New Json
Dados.Parse("{""nome"":""Controle"",""sensibilidade"":1.5}")
Debug.Print(Dados.GetString("nome"))
Debug.Print(Dados.GetDouble("sensibilidade"))

Dados.SetDouble("sensibilidade", 2.0)
Dim Caminho As String = Files.AppPath & "controle.json"
Files.WriteText(Caminho, Dados.Stringify(True), "UTF-8", True)
Dados.Parse(Files.ReadText(Caminho))
```

Use um projeto salvo para compor caminhos com `Files.AppPath`. Para gravar ou ler a configuração uma vez, use a aba Inicialização. Veja [Files.ReadText e WriteText](FILES_API.md#texto-com-codificação).

| Método | Contrato |
|---|---|
| `Parse(Texto) As Boolean` | Lê o documento completo; retorna `True` ou gera erro. Uma falha preserva o documento anterior. |
| `Stringify([Indentado As Boolean = False]) As String` | Serializa a árvore inteira, inclusive arrays, objetos aninhados e valores `null`. |
| `Clear() As Boolean` | Reinicia para um objeto vazio. |
| `Has(Chave) As Boolean` | Testa a presença da chave, inclusive com valor `null`. |
| `IsNull(Chave) As Boolean` | Testa se uma chave existente tem valor `null`. |
| `GetString`, `GetLong`, `GetDouble`, `GetBoolean` | Lê uma chave do objeto raiz com o tipo indicado. |
| `SetString`, `SetLong`, `SetDouble`, `SetBoolean`, `SetNull` | Insere ou substitui uma chave no objeto raiz. |
| `Remove(Chave) As Boolean` | Remove a chave e informa se ela existia. |

As chaves são exatas (`Nome` e `nome` são distintas); um ponto faz parte da chave. `Parse` aceita arrays e escalares na raiz, mas os métodos por chave requerem um objeto raiz. Chave ausente em um getter ou em `IsNull` gera erro `9`; `null` e outros tipos incompatíveis em getters tipados geram `13`. `GetLong` lê um número escrito como inteiro decimal e preserva todos os 64 bits com sinal; para frações e expoentes use `GetDouble`. Valores fora do intervalo numérico geram erro `6` na conversão.

O parser rejeita sintaxe inválida, chaves duplicadas e pares substitutos Unicode incompletos. Limites: 1 MiB de texto UTF-8 no `Parse`/`Stringify`, 64 níveis de aninhamento, 32.768 nós e o limite normal da `String` no modo do projeto. Em `Option String Code ANSI`, textos não representáveis ao retornar ao script geram erro de codificação; prefira o modo Unicode para intercâmbio geral.

## Navegar e editar pelo caminho

Os métodos terminados em `At` usam [JSON Pointer (RFC 6901)](https://www.rfc-editor.org/rfc/rfc6901). `""` seleciona a raiz; cada `/` separa um segmento. Ao atravessar um array, use um índice decimal base zero, sem zeros à esquerda. Em um objeto, o segmento é a chave literal: `/a.b` seleciona a chave `a.b`, `/a~1b` seleciona `a/b`, `/~0` seleciona `~` e `/` seleciona a chave vazia na raiz.

```vb
Dim Dados As New Json
Dados.Parse("{""output"":[{""content"":[{""text"":""primeiro""}]}]}")
Debug.Print(Dados.GetStringAt("/output/0/content/0/text"))
Dados.SetJsonAt("/output/0/content/-", "{""text"":""segundo""}")
Debug.Print(Dados.CountAt("/output/0/content")) // 2
```

| Método | Contrato |
|---|---|
| `HasAt(Caminho) As Boolean` | Testa se o nó existe; `null` também existe. |
| `TypeAt([Caminho = ""]) As String` | Retorna `Object`, `Array`, `String`, `Number`, `Boolean` ou `Null`. |
| `CountAt([Caminho = ""]) As Long` | Conta os itens do array ou as chaves do objeto no caminho. |
| `IsNullAt(Caminho) As Boolean` | Testa se o nó existente é `null`. |
| `GetStringAt`, `GetLongAt`, `GetDoubleAt`, `GetBooleanAt` | Leem o nó tipado sem mudar o documento. `GetLongAt` preserva a precisão de 64 bits. |
| `GetJsonAt(Caminho) As String` | Serializa apenas o nó selecionado, inclusive objetos e arrays. |
| `SetStringAt`, `SetLongAt`, `SetDoubleAt`, `SetBooleanAt`, `SetNullAt` | Gravam o valor indicado. |
| `SetJsonAt(Caminho, Texto) As Boolean` | Analisa e grava um valor JSON completo: objeto, array, escalar ou `null`. |
| `RemoveAt(Caminho) As Boolean` | Remove uma chave ou um item de array; os itens posteriores avançam uma posição. Retorna `False` se o caminho não existe. Use `Clear` para limpar a raiz. |

Em um objeto, os setters criam a última chave se faltar; os nós intermediários precisam existir. Em um array, use um índice existente para substituir ou `/-` no fim para acrescentar um item. O segmento `-` é literal se estiver em um objeto. O caminho vazio nos setters substitui a raiz. Uma edição inválida, cancelada ou que ultrapasse os limites preserva o documento anterior.

Caminho malformado gera erro `5`. Nó ausente gera `9` nas leituras tipadas e nos setters que exigem um alvo existente. Tipo incompatível, inclusive atravessar um nó escalar como se fosse um objeto ou array, gera `13`. Os métodos sem `At` mantêm a consulta pela chave exata do objeto raiz.

Exemplo: `examples/Json_Navegacao.spie`.
