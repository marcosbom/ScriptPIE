# Conversão de texto para números — casts e Val

## Cast numérico estrito

```vb
Dim Real As Double = (Double)"-123.45"
Dim Inteiro As Long = (Long)"9007199254740993"
Dim Truncado As Integer = (Integer)"-123.99"  // -123
```

Byte, Short, Integer, Long, Float e Double aceitam String em cast explícito. Não há conversão implícita em atribuição, operador ou parâmetro numérico. Boolean continua separado.

O texto inteiro, exceto espaços ASCII externos, deve obedecer à gramática decimal:

`[sinal] (digitos [ . [digitos] ] | . digitos) [ e|E [sinal] digitos ]`

Pelo menos um dígito na mantissa e, se houver e/E, pelo menos um no expoente. São válidos `+12`, `-.5`, `5.`, `1.25e-2` e espaços/tab/quebras externos. Não são válidos moeda, unidade, vírgula, separadores de milhares, espaços internos, prefixos de base, NaN ou Infinity. Não há dependência do locale do Windows ou da biblioteca C/C++.

- Texto inválido/vazio: erro 13.
- Valor fora da faixa do destino: erro 6.
- Casts inteiros truncam em direção a zero antes de conferir a faixa do destino, como os casts numéricos existentes. O cálculo usa dígitos e expoente decimais exatos, sem passagem por Double; preserva Long acima de 2^53, incluindo mínimo/máximo.
- Float é arredondado diretamente para 32 bits e Double para 64 bits. Subnormais são aceitos; underflow segue zero IEEE com sinal. Overflow não produz infinito.
- Casts textuais funcionam também em Const e valores padrão Optional; erros de conteúdo/faixa nesses contextos são de compilação. Em instruções normais, a validação é de runtime e aceita On Error.
- O operando é avaliado uma vez. Um cast passado a ByRef é um temporário convertido, sem compartilhar o armazenamento da String.

## Val(Texto As String) As Double

```vb
Dim Preco As Double = Val("R$ 5,66")              // 5.66
Dim Brasileiro As Double = Val("R$ 1.234,56")      // 1234.56
Dim Internacional As Double = Val("$ 1,234.56")    // 1234.56
Dim Medida As Double = Val("temperatura: -1,25e2 C") // -125
Dim Primeiro As Double = Val("lote 12; total 34")   // 12
```

Val percorre a String da esquerda para a direita e devolve o **primeiro número decimal**, sempre como Double. Pode ignorar moeda, palavras ou quaisquer unidades antes do número. Para quando esse primeiro número termina; não soma nem junta números separados. Se não encontrar número, devolve 0. Um primeiro número igual a zero também devolve 0.

### Sinal, decimal, milhares e expoente

- Sinal + ou - pertence ao número quando está imediatamente antes dos dígitos ou do separador decimal seguido de dígito. `- 5` produz 5; `-.5` produz -0.5.
- Um único ponto ou vírgula é decimal: `5,66` e `5.66` produzem 5.66; `1,234` e `1.234` produzem 1.234.
- Com os dois separadores, o formato agrupado exige de um a três dígitos no primeiro grupo e exatamente três nos grupos de milhares; o outro separador introduz a fração. Assim, `1.234,56` e `1,234.56` produzem 1234.56. Em um número completo válido, o último separador é o decimal.
- Repetições do mesmo separador com grupos válidos de três representam milhares: `1.234.567` e `1,234,567` produzem 1234567. Não se adivinha agrupamento em um separador único.
- Se o agrupamento não for válido, fica o primeiro prefixo decimal válido: `1,2.3` produz 1.2, `12.34,56` produz 12.34. Pontuação depois de um agrupamento válido encerra o número: `1.234,56, outro 99` produz 1234.56.
- Expoente e/E é aceito depois da mantissa, com sinal opcional e dígitos, sem agrupamento. Se estiver incompleto, termina antes do e/E: `1e+ texto` produz 1.
- A primeira sequência numericamente válida fora da faixa Double gera erro 6; não é ignorada para buscar outro número posterior.

Val requer String (erro 13 para outro tipo) e um argumento (erro 5 para quantidade inválida). O comportamento é próprio do ScriptPIE; inclui busca no texto e vírgula decimal conforme o pedido do autor.

## Armazenamento e execução

ANSI e Unicode são processados diretamente por unidades contadas no cabeçalho, sem converter todo o texto para UTF-8 nem usar strlen. NUL interno encerra um número, mas não a varredura anterior a ele: `Val(Chr(0) & "5,66")` produz 5.66. O cast estrito rejeita NUL como conteúdo não numérico. Unidades UTF-16 não ASCII, inclusive substitutos isolados, são prefixo/separador no Val e conteúdo inválido no cast.

Nenhuma operação altera o texto original. Varredura, validação e normalização cooperam com Stop e o orçamento BASIC; não são chamadas DLL excluídas do prazo. O destino só recebe o resultado após sucesso. Erros posteriores seguem as regras normais de variáveis/saídas/On Error.

Ajuda, realce e formatação incluem Val e os casts. Watch inspeciona variáveis de resultado; não executa Val ou outras funções arbitrárias. Exemplo: `examples/Conversoes_Texto.spie`.

## Validação

Foram aprovadas 8494 verificações específicas: 2400 casos de casts inteiros com oráculo independente Python Decimal, 700 textos monetários com resultado gerado por centavos inteiros, ambos repetidos em ANSI/Unicode, além de limites/overflow, truncamento, precisão Long, IEEE/subnormais, NUL, erros, Const/Optional e cancelamento. As 40 suítes de regressão passaram, incluindo ajuda/formatação e o smoke da IDE.

O exemplo foi conferido na IDE real: cast -123.45; truncamento -123; Val de R$ 5,66 = 5.66; ambos os formatos de milhares = 1234.56; notação científica = -125; primeiro número = 12; ausência = 0 e erro 13 no cast de moeda sem alterar o destino. F5/F12 e fechamento foram confirmados. Evidência: docs/numeric-text-verification.json.
