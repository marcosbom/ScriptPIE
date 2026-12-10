# XInput — controles Xbox / XInput físicos

Exemplo executável: [`examples/XInput.spie`](../examples/XInput.spie).

No Windows, `XInput.spx` é carregado automaticamente quando um script usa esta API, inclusive em projetos existentes sem `#Library`.

O objeto `XInput` acessa diretamente a API nativa do Windows (`xinput1_4.dll`, com fallback para `xinput1_3.dll` e `xinput9_1_0.dll`), sem driver externo, para até **4 controles físicos** (slots `1..4`).

Controles XInput **não são filtrados** do objeto `Joystick` (SDL3), mantendo scripts genéricos de `Joystick` funcionando normalmente.

## Modelo unificado (`XInput` padrão e `As New XInput`)

- **`XInput` padrão:** nasce automaticamente vinculado (`Attached = True`, `Index = 1`) ao slot XInput `1`.
- **`As New XInput`:** nasce desvinculado (`Attached = False`, `Connected = False`, `Index = 0`) até o script chamar `Attach(Slot)` (`1..4`).

| Membro | Tipo / Assinatura | Semântica |
|---|---|---|
| `Count` | `Long` | Quantidade de controles XInput conectados no momento (`0..4`). |
| `DeviceConnected(Slot)` | `Boolean` | `True` se o slot `1..4` está fisicamente conectado (inventário sem vincular). |
| `DeviceSubType(Slot)` | `Long` | Retorna `XInputSubType` do slot `1..4` (`XInputSubType.Unknown` se desconectado). |
| `Attach(Slot)` | `Boolean` | Vincula a instância ao slot `1..4` (fora da faixa gera erro `5`). Retorna `True` se conectado agora e mantém `Attached = True` mesmo quando desligado, reconectando automaticamente quando ligar. |
| `Detach()` | `Sub` | Remove o vínculo (`Attached = False`, `Connected = False`, `Index = 0`) e zera a vibração do slot se esta instância a controlava. |
| `Attached` | `Boolean` | `True` quando a instância possui um slot alvo configurado. |
| `Connected` | `Boolean` | `True` quando `Attached = True` e o controle do slot está fisicamente conectado neste ciclo. |
| `Index` | `Long` | Slot XInput vinculado (`1..4` quando `Attached = True`; `0` quando desvinculado). |
| `LastError` | `String` | Diagnóstico textual (vazio quando ok). |

## Eixos e gatilhos (somente leitura)

Sem zona morta implícita — use `DeadZone(...)` no script quando desejar. Valores neutros (`0.0`) quando desconectado ou desvinculado.

| Propriedade | Tipo | Faixa e convenção |
|---|---|---|
| `LeftStickX`, `RightStickX` | `Double` | `-1.0` (esquerda) a `+1.0` (direita). |
| `LeftStickY`, `RightStickY` | `Double` | `-1.0` (cima) a `+1.0` (baixo) — padronizado com `Joystick.Y`, `VirtualJoy.Y` e `Mouse.Y`. |
| `LeftTrigger`, `RightTrigger` | `Double` | `0.0` (solto) a `+1.0` (totalmente pressionado), independentes entre si. |

## Botões (somente leitura, compatíveis com funções temporais)

Todos os 15 botões são `Boolean` e aceitam `Pressed`, `Released`, `PressCount`, `ReleaseCount`, `HeldTime` e `HeldDown` (tanto em `XInput` quanto em `As New XInput` e dentro de `With`):

- Face: `A`, `B`, `X`, `Y`
- Ombros: `LeftShoulder`, `RightShoulder`
- Cliques nos analógicos: `LeftThumb`, `RightThumb`
- D-Pad: `Up`, `Down`, `Left`, `Right`
- Sistema: `Start`, `Back`, `Guide` *(lido via `XInputGetStateEx` quando disponível no Windows; `False` caso contrário)*

## Vibração / Motores (`LeftMotor`, `RightMotor`)

| Membro | Tipo / Assinatura | Semântica |
|---|---|---|
| `LeftMotor` | `Double` | Motor esquerdo (baixa frequência / vibração pesada), `0.0..1.0`. Leitura e escrita. |
| `RightMotor` | `Double` | Motor direito (alta frequência / vibração fina), `0.0..1.0`. Leitura e escrita. |
| `SetVibration(Left, Right)` | `Sub` | Define os dois motores de uma vez (`0.0..1.0`). |
| `StopVibration()` | `Sub` | Zera ambos os motores (`0.0`). |

- **Persistência:** os valores dos motores **persistem entre ciclos** até o script alterá-los ou chamar `StopVibration()`.
- **Limitação automática:** valores finitos fora de `0.0..1.0` são limitados automaticamente às bordas (sem interromper o script); valores não finitos geram erro `5`.
- **Tolerância silenciosa:** escritas em instâncias desvinculadas ou controles desconectados são ignoradas silenciosamente.
- **Segurança e transacionalidade:** falhas em instruções/rotinas revertem a alteração (`OutputGuard`); a pausa do depurador (`F5`/`F8`/breakpoint) suspende e retoma os motores; `F12`, erro fatal, `Detach()` e desconexão zeram imediatamente os motores (na reconexão, o controle volta silencioso até nova escrita).

## Metadados e bateria (somente leitura)

| Propriedade | Tipo | Enums |
|---|---|---|
| `SubType` | `Long` | `XInputSubType`: `Unknown`, `Gamepad`, `Wheel`, `ArcadeStick`, `FlightStick`, `DancePad`, `Guitar`, `GuitarAlternate`, `DrumKit`, `GuitarBass`, `ArcadePad` |
| `BatteryType` | `Long` | `XInputBatteryType`: `Disconnected`, `Wired`, `Alkaline`, `NiMH`, `Unknown` |
| `BatteryLevel` | `Long` | `XInputBatteryLevel`: `Empty`, `Low`, `Medium`, `Full` |
| `Wireless` | `Boolean` | `True` quando o controle anuncia conexão sem fio (`XINPUT_CAPS_WIRELESS`). |

```vb
// Inicialização
Public P2 As New XInput
P2.Attach(2)

// Loop Principal
If XInput.Connected Then
    Mouse.X = XInput.LeftStickX : Mouse.Y = XInput.LeftStickY
    Keyboard.Space = XInput.A
    If Pressed(XInput.Start) Then Debug.Print("Start!")
    XInput.LeftMotor = XInput.LeftTrigger
    XInput.RightMotor = XInput.RightTrigger
End If
```
