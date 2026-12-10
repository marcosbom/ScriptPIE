# Atribuições compostas

`+=`, `-=`, `*=`, `/=`, `&=`, `<<=`, `>>=`, `Mod=`, `And=`, `Or=` e `Xor=` combinam o valor atual do destino com uma expressão e gravam o resultado. São instruções, sem valor de retorno.

```vb
Valor += 1
Buffer(ObterIndice()) += 10
Fonte.Buscar().Valor *= 2
Mascara Or= 0x04
Texto &= "!"
```

A instrução resolve o destino primeiro e o retém até a gravação. Cada expressão de índice, chave, chamada e acesso intermediário é avaliada uma única vez. Uma propriedade de classe requer `Property Get` para a leitura e `Property Let` para a gravação. O getter final é chamado antes do lado direito e o setter final é chamado uma vez após calcular e validar o resultado. Isso vale mesmo se o lado direito trocar a variável que apontava para o objeto.

As operações seguem as regras dos operadores já existentes: `&=` concatena `String`, `And=` e `Or=` preservam o curto-circuito em Boolean, e `/=` usa divisão inteira quando os dois operandos são inteiros. `And=`, `Or=` e `Xor=` fazem operações bit a bit quando os operandos são inteiros. As regras de tipos, larguras, `Wrap` e checagem de faixa continuam válidas. Em caso de erro no cálculo ou na conversão não há gravação do resultado; efeitos já executados pelo código do getter, do índice ou do lado direito não são desfeitos.

Destinos são escalares graváveis: variáveis, campos, propriedades e elementos de arrays ou coleções. Um array inteiro, uma constante ou uma unidade indexada de `String` não é destino de atribuição composta.
