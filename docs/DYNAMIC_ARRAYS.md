# Arrays dinâmicos, ReDim e For Each

## Declaração e dimensionamento

```vb
Dim valores() As Double
ReDim valores(0 To 99)
valores(0) = 10.5
ReDim Preserve valores(0 To 199)

For Each valor As Double In valores
    Debug.Print(valor)
Next
```

A declaração sem limites cria um descritor dinâmico, inicialmente sem dimensões. ReDim recebe limites inteiros em runtime e mantém o tipo declarado. A forma ReDim valores(99) usa limite inferior zero; a forma completa permite negativos. Limites são inclusivos e avaliados uma vez, da esquerda para a direita. Esta versão é unidimensional.

- Sem Preserve: substitui o armazenamento e reinicializa todos os elementos, mesmo com os mesmos limites. Pode mudar o limite inferior.
- Com Preserve: conserva os elementos existentes, inicializa a parte nova e descarta o excedente ao reduzir. O limite inferior de array já dimensionado deve permanecer igual; mudar gera erro 9. Em descritor sem dimensões, Preserve faz a primeira alocação.
- Tipo dos elementos é fixo: Byte, Short, Integer, Long, Float, Double, Currency, Boolean, String, Date ou Type declarado. Arrays de objetos continuam sem layout fixo suportado.
- ReDim requer array dinâmico declarado com (). Array fixo, como Dim A(99) As Double, não é redimensionável. Campos array de Type continuam fixos.
- Limites inválidos, invertidos ou acima de 16384 elementos geram erro 9; tipo de limite não inteiro gera erro 13. Há limite de 65536 elementos vivos por Runtime, incluindo cópias ByVal e arrays de outras rotinas. Recursos excedidos seguem erro fatal 1003.

O candidato é alocado, inicializado e validado antes da troca. Falha não altera os limites/elementos anteriores; efeitos explícitos de funções usadas nos limites seguem as regras normais de variáveis. A substituição pode reutilizar o crédito do armazenamento antigo que será liberado, preservando o limite final de elementos vivos.

Sem dimensões, Length=0 e ByteLength/SizeOf retornam zero para tipo de largura fixa. LBound, UBound e acesso a elementos geram erro 9. Array String não ganha layout binário fixo por ser dinâmico. O Watch publica um descritor vazio e indica ausência de dimensões em consultas de limites.

## Escopo e parâmetros

No Loop, `Dim` cria um descritor novo a cada ciclo: o array dinâmico começa sem dimensões. Use `Static` para preservar descritor e dados entre ciclos. Nas rotinas, `Dim` cria um descritor por chamada e `Static` o preserva entre chamadas.

```vb
Sub Expandir(ByRef dados() As Double, ByVal final As Long)
    ReDim Preserve dados(LBound(dados) To final)
End Sub
```

ByRef compartilha o descritor: redimensionar dentro da rotina atualiza o array do chamador, inclusive após encaminhamento entre rotinas. ByVal copia descritor e valores, conservando o tipo, os limites e se o array é dinâmico/fixo. Um descritor dinâmico ainda sem dimensões também pode ser passado para a rotina que fará o primeiro ReDim.

Um parâmetro array tipado continua aceitando arrays fixos; tentar ReDim quando o argumento concreto for fixo gera erro 9. Parâmetro Any continua escalar; arrays inteiros usam os parâmetros array tipados.

## For Each tipado

```vb
For Each valor As Double In valores
    // valor é uma cópia do elemento atual
Next valor
```

- Visita em ordem crescente de índices, inclusive quando LBound é negativo.
- A fonte é capturada uma única vez. Campos array fixos de Type também podem ser enumerados, inclusive com proprietário indexado por uma chamada.
- O tipo da variável deve coincidir exatamente com o tipo dos elementos. Sem As, usa uma variável já declarada: For Each valor In valores.
- A declaração inline segue o escopo de `Dim`, sem criar escopo de bloco. No Loop v2 a variável dura um ciclo; na rotina, dura uma chamada. O nome não pode duplicar outra declaração nesse escopo. Após o laço, conserva o último valor; array vazio não altera uma variável já existente.
- Atribuir à variável de iteração não escreve no array. Strings usam semântica de valor/COW e Type é copiado. Acesso explícito por índice pode modificar os elementos, incluindo os que ainda serão visitados.
- Array dinâmico sem dimensões executa zero iterações.
- Exit For encerra o laço correto. Next opcionalmente repete o nome; nome diferente é erro. GoTo/Return/On Error/Resume seguem as regras existentes de região e escopo.
- A enumeração participa do orçamento/cancelamento e da depuração por instrução. A atualização interna do iterador não cria uma parada de passo adicional no cabeçalho.

## Armazenamento em uso — erro 10

ReDim não troca o buffer enquanto houver um For Each ativo, uma referência a elemento por ByRef, um destino indexado sendo atribuído ou uma chamada nativa usando aquele armazenamento. Nesses casos gera erro 10 (ArrayLocked), recuperável por On Error.

O bloqueio protege o endereço e os limites, não os valores: escrever elementos por índice continua permitido. Ao sair por Next, Exit For, GoTo, Return, erro ou Stop, as referências são liberadas. Um estado salvo para Resume mantém o armazenamento protegido até ser retomado/descartado.

Parâmetros array BASIC ByRef compartilham o descritor sem prender o buffer por si só, permitindo ReDim dentro da rotina. Arrays nativos/Byte buffers conservam endereços físicos contíguos e ficam protegidos inclusive durante a avaliação de argumentos posteriores. Views de campos de Type indexado também mantêm o array proprietário vivo e protegido.

## Retorno de arrays por Function

O tipo dos elementos e a quantidade de dimensões (uma) fazem parte da assinatura. `As Long()` retorna limites definidos em execução; `As Long(1 To 99)` garante exatamente `1 To 99`, inclusive. Limites fixos devem ser expressões constantes inteiras e seguem os mesmos limites de `Dim`. O tipo pode ser outro tipo válido de elemento de array.

```vb
Function Construir(ByVal N As Long) As Long()
    ReDim Construir(0 To N)
    Construir(0) = 1
    Construir(N) = (Construir)(0) + N
End Function

Function TabelaFixa(ByVal N As Long) As Long(1 To 99)
    TabelaFixa(1) = N
    TabelaFixa(99) = N + 1
End Function
```

A variável de retorno tem o nome da função e é nova a cada chamada. Para retorno dinâmico, começa sem dimensões; para retorno fixo, já nasce dimensionada e com os valores padrão do tipo. Ela pode ser preenchida por índice ou receber o array inteiro de outra variável. `Return outroArray` atribui o array e encerra a função; `Return` sem argumento, `Exit Function` e o fim da função devolvem o resultado atual.

```vb
Dim dados() As Long
Dim tabela(1 To 99) As Long
dados = Construir(4)
tabela = TabelaFixa(10)
```

- Atribuição inteira e `Return` exigem o **mesmo tipo de elemento**. Um destino dinâmico adota os limites da origem; um destino fixo exige os mesmos limites inferior e superior, não apenas o mesmo número de elementos. Incompatibilidades de limites conhecidas são detectadas na compilação; as demais geram erro 9 antes de alterar o destino.
- Copiar um array nomeado, inclusive um `Static` ou parâmetro, não cria um alias. Atribuição inteira não pode substituir um buffer em uso (`ArrayLocked`, erro 10).
- Uma chamada que retorna array pode ser fonte de `For Each`, `LBound`/`UBound`, das propriedades `.Length`, `.LowerBound`, `.UpperBound` e `.ByteLength`, ou de um parâmetro array BASIC `ByVal`. Para passar por `ByRef`, guarde o resultado em uma variável primeiro. Para ler um elemento fora da função, guarde o resultado e use o índice nessa variável.

### Leitura ambígua e chamada recursiva

Dentro de `Construir`, `Construir(0) = 1` escreve no array de retorno. Em uma expressão como `X = Construir(0)`, se `0` puder ser tanto índice quanto argumento de uma chamada recursiva, a compilação para no nome da função. O tipo esperado do resultado não desempata os dois sentidos.

```vb
X = (Construir)(0)          // leitura explícita do elemento
Return Call Construir(N-1)  // chamada recursiva explícita que retorna o array
```

Quando só a leitura é possível pela assinatura, por exemplo `Fixa(1)` dentro de `Function Fixa() As Long(1 To 99)`, a expressão simples funciona. Fora da própria função, `Construir(0)` chama a função e produz o array inteiro.

Exemplo: `examples/Retorno_Arrays.spie`.

## Integração

Tipos, arrays numéricos contíguos, Currency/Date, String, Type, serial/HID, Declare e ordenação continuam utilizando a mesma interface de buffers. Há um descritor compartilhado para identidade e um empréstimo de buffer com lifetime explícito para acessos/nativo/enumeração.

Ajuda, realce, formatação, navegação da variável inline e snapshots/Watch incluem a sintaxe nova. Exemplo executável sem saídas de dispositivos: examples/Arrays_Dinamicos.spie.

## Validação

Foram aprovadas 21627 verificações específicas, incluindo 600 sequências de redimensionamento comparadas a um vetor independente, limites dinâmicos, crescimento/redução/Preserve, tipos escalares/Type/String com NUL, ByRef/ByVal/Static, enumeração por valor, captura única da fonte, empréstimos de buffers/referências, Exit For/GoTo/Return/Resume/erro fatal, ABI nativa e limite de elementos com substituição atômica. As 44 suítes de regressão passaram.

Na IDE real, o exemplo conservou 10.5 no índice zero após crescer de 100 para 200 elementos; For Each contou 200 valores e somou 10.5. Watch mostrou Length=200, LBound=0, UBound=199 e o último elemento zero. F5/F12 e fechamento confirmados. Evidência: docs/dynamic-arrays-verification.json.
