# Mouse — posição absoluta, movimento relativo e rolagem

| Propriedade | Tipo | Contrato |
| --- | --- | --- |
| `Connected` | Boolean | Somente leitura; há pelo menos um mouse detectado via Raw Input. |
| `X`, `Y` | Double | Posição absoluta do cursor na tela principal em `-1.0..+1.0` (`-1` = esquerda/topo, `0` = centro, `+1` = direita/base). Valores fora da faixa são limitados automaticamente. |
| `CursorPosX`, `CursorPosY` | Long | Posição absoluta do cursor em pixels na tela principal (`0..Largura-1`, `0..Altura-1`). Valores fora da tela são limitados às bordas. |
| `DeltaX`, `DeltaY` | Double | Movimento relativo por ciclo; valores positivos deslocam para a direita e para baixo, com acumulação de frações. |
| `Wheel` | Double | Rolagem vertical; `1` equivale a um passo para cima. |
| `WheelUp`, `WheelDown` | Boolean | Leitura: `True` se houve rolagem física naquele sentido no ciclo. Escrita: dispara 1 passo na transição `False -> True`. |
| `LeftButton`, `RightButton`, `MiddleButton`, `Button4`, `Button5` | Boolean | Estado dos botões na entrada física ou estado desejado na saída simulada. |

## Posição absoluta (`X`/`Y` e `CursorPosX`/`CursorPosY`)

`Mouse.X` e `Mouse.Y` usam a mesma faixa `-1.0..+1.0` dos eixos de joystick, permitindo mapeamento direto:

```vb
Mouse.X = Joystick.X : Mouse.Y = Joystick.Y
```

- A leitura observa o cursor real no início do ciclo, inclusive a posição atingida por uma saída simulada anterior.
- Atribuir só um eixo conserva o pixel do outro eixo capturado no início do ciclo; não atribuir deixa o mouse físico livre.
- Se o mesmo ciclo escrever em `X`/`Y` e em `CursorPosX`/`CursorPosY`, **a última atribuição vence** (por eixo).
- Valores fora dos limites da tela são limitados automaticamente às bordas (sem interromper o script). `CursorPosX`/`CursorPosY` exigem valores inteiros; `X`/`Y` exigem números finitos.

## Movimento relativo (`DeltaX`/`DeltaY`) e rolagem (`Wheel`/`WheelUp`/`WheelDown`)

```vb
// Movimento relativo proporcional ao analógico
Mouse.DeltaX = DeadZone(Joystick.X, 0.15) * 5
Mouse.DeltaY = DeadZone(Joystick.Y, 0.15) * 5

// Rolagem por clique (1 passo na transição False -> True)
Mouse.WheelUp = Joystick.Button5
Mouse.WheelDown = Joystick.Button6

// Repetição controlada enquanto segura
If Joystick.Button5 And Every(0.1) Then Mouse.WheelUp = True
```

- Se o mesmo ciclo escrever posição absoluta e `DeltaX`/`DeltaY`, o movimento absoluto é aplicado primeiro e o relativo logo em seguida.
- Se `Wheel` e `WheelUp`/`WheelDown` forem usados no mesmo ciclo, os passos são somados.
