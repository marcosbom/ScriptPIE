# Split — tokens sequenciais e instâncias independentes

## Uso imediato

Existe uma instância padrão por execução, pronta para uso sem declaração:

```vb
Split.Text = "x y z"
While Split.Next()
    Debug.Print(Split.Value)
Wend
```

Os valores iniciais são Text vazio, Delimiter igual a um espaço e Compare igual a vbBinaryCompare. O texto usa snapshot com semântica de String; modificar a variável de origem não altera o texto já atribuído ao objeto.

## Interface

| Membro | Contrato |
|---|---|
| Text As String | Atribuir sempre reinicia a enumeração, limpa resultado e invalida os limites de tokens preparados. |
| Delimiter As String | Separador literal inteiro, podendo ter várias unidades. Padrão espaço. Alterar invalida a enumeração; atribuir o mesmo valor não a reinicia. |
| Compare As Long | vbBinaryCompare (0), vbTextCompare (1), vbUseCompareOption (-1, atualmente binário). Alterar reinicia; demais valores geram erro 5. |
| Next() As Boolean | Avança um token; False no fim, sem voltar ao início automaticamente. |
| Value As String | Token atual, inclusive String vazia válida. Somente leitura. |
| Index As Long | Posição inicial do token atual em Text, base 1. Não é a ordem do token. |
| Length As Long | Comprimento do token atual em unidades do armazenamento. |
| Success As Boolean | Há um token atual válido. Somente leitura, sem consumo. |
| Reset() | Reinicia a enumeração e limpa resultado, preservando texto, configuração e limites já indexados. |
| Token(indice As Long) As String | Consulta diretamente o token de ordem base 1, sem alterar cursor, Value, Index, Length ou Success. |

Após o fim, Success=False, Index/Length=0 e Value vazio. Token(N) pode consultar dados antes, durante ou depois da enumeração, inclusive depois do fim, sem reiniciar Next. Índice inexistente, zero ou negativo gera erro 9 antes de alterar qualquer resultado público.

```vb
Split.Text = "x;y;z"
Split.Delimiter = ";"
Primeiro = Split.Token(1)
Split.Next() // Continua sendo o primeiro avanço.
Terceiro = Split.Token(3)
// Value ainda é x; o próximo Next devolve y.
```

## Campos vazios e separadores

`a;;b;` separado por `;` produz quatro tokens: a, vazio, b, vazio. Campo vazio é um resultado com Success=True e Length=0. Campo vazio final pode iniciar em Len(Text)+1.

O separador é uma sequência literal, não um conjunto de caracteres nem um padrão Regex. `::` procura os dois caracteres juntos. Ocorrências não se sobrepõem. Separador vazio devolve o texto não vazio inteiro como um token. Text vazio não produz tokens. Separador ausente devolve o texto inteiro. Não há Trim automático.

NUL interno pertence ao texto e pode também ser o separador. O motor respeita o tamanho do cabeçalho e não corta no primeiro NUL. Índices e comprimentos são bytes ANSI de 8 bits ou unidades Unicode UTF-16 de 16 bits, como Len e Texto(I).

Compare binário usa busca KMP e prepara o separador uma vez. Compare textual usa o mesmo serviço NLS das funções BASIC no Windows, incluindo comparação sem distinguir caixa; no Core isolado há fallback portátil ASCII/Latin-1. Posições NLS são convertidas para unidades do armazenamento antes de atualizar limites.

## Instâncias declaradas

```vb
Dim Linhas As New Split
Dim Campos As New Split
Linhas.Text = "a;b||c;d"
Linhas.Delimiter = "||"
Campos.Delimiter = ";"
While Linhas.Next()
    Campos.Text = Linhas.Value
    While Campos.Next()
        Debug.Print(Campos.Value)
    Wend
Wend
```

As três instâncias (Split padrão, Linhas e Campos) têm dados/configuração/cursores independentes. O contexto interno reinicia apenas quando Text é atribuído no próprio contexto, a configuração muda ou Reset é chamado.

- Dim no Loop cria a instância quando a declaração é alcançada e a conserva entre ciclos.
- Dim local cria uma instância por chamada de rotina.
- Static As New Split conserva a instância entre chamadas.
- Dim As Split sem New declara uma referência inicialmente não inicializada; pode receber outra referência. Usá-la antes de inicializar gera erro 91.
- Atribuição de objetos copia a referência; duas variáveis podem apontar para a mesma instância.
- Parâmetro ByVal As Split copia a referência: métodos ainda atuam no mesmo objeto. ByRef também permite reatribuir a referência do chamador.
- Funções BASIC podem retornar As Split, mantendo a instância viva após o retorno.

As New cria Split ou Regex (veja REGEX_API.md). A instância padrão não pode ser reatribuída. Arrays de objetos, campos packed contendo objetos e objetos na ABI de DLL não são armazenamento fixo suportado. Objetos e referências são liberados pelo ownership do runtime quando deixam de ser usados.

## Processamento e inspeção

A implementação guarda posições/comprimentos, não um array de Strings. Next descobre limites incrementalmente; Token(N) estende esse índice interno quando necessário e materializa somente o token solicitado. Esse cache não modifica o estado público da enumeração. Reset pode reutilizá-lo.

Varredura, preparação e indexação cooperam com o orçamento/cancelamento do Core. Um erro de consulta não avança o cursor público. Propriedades e tipos das instâncias aparecem no Watch por snapshots; a inspeção não executa Next ou Token. Para acompanhar um acesso direto, atribua Token(N) a uma variável ou consulte Value durante a enumeração.

Erros: 5 para membro/configuração/quantidade de argumentos inválidos ou escrita em resultado somente leitura; 9 para índice de token inexistente; 13 para tipo incompatível; 91 para referência não inicializada; 1001/1002 para orçamento/cancelamento fatais. On Error segue o contrato normal.

Exemplo executável: examples/Split_Fontes.spie. Testes: SplitTests.cpp, incluindo oráculo independente para separadores, instâncias aninhadas, acesso direto sem consumo, NLS e vida útil de objetos.

## Validação

Foram aprovadas 20523 verificações próprias de Split, incluindo um oráculo independente para combinações de texto/separador, consultas fora de ordem, campos vazios, NUL, ANSI/UTF-16, comparação NLS e referências/escopos/retorno de objetos. As 39 suítes de regressão passaram.

Na IDE real, Split_Fontes.spie manteve a fonte padrão independente, enumerou cinco campos em dois níveis e confirmou que Linhas.Token(2) devolveu c;; sem mudar Linhas.Value, que continuou a;b. F12 e fechamento foram confirmados. Evidências: docs/split-verification.json e build/split-gui-verification.json.
