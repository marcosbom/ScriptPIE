# API `DualShock` no ScriptPIE

No Windows, `DualShock.spx` é carregado automaticamente quando um script usa esta API, inclusive em projetos existentes sem `#Library`.

O objeto nativo **`DualShock`** oferece acesso direto e padronizado a controles PlayStation (**DualShock 3 / PS3**, **DualShock 4 / PS4** e **DualSense / PS5**) via **SDL3 HIDAPI**, seguindo o mesmo modelo do objeto `XInput`:

- Suporta até **4 slots** simultâneos (`1..4`).
- A instância padrão **`DualShock`** já nasce vinculada ao slot `1` (`Attach(1)`).
- Controles adicionais usam `Public P2 As New DualShock` seguido de `P2.Attach(2)`.
- **Não filtra** o controle de `Joystick`: você pode usar `DualShock` pelos recursos avançados (nomes de botões PlayStation, sensores Sixaxis/IMU, touchpad 2 dedos, Lightbar RGB, bateria e diagnóstico de driver) mantendo compatibilidade total com `Joystick`.

## Compatibilidade no Windows (USB e Bluetooth)

| Modelo | USB | Bluetooth | Observações |
|---|---|---|---|
| **DualShock 4 (PS4)** | Plug-and-play | Plug-and-play (pareamento padrão do Windows: segure `Share + PS` até piscar rápido) | Botões, gatilhos `L2`/`R2`, acelerômetro/giroscópio, touchpad 2 dedos, vibração, Lightbar RGB e bateria funcionam sem driver extra. |
| **DualSense / Edge (PS5)** | Plug-and-play | Plug-and-play (segure `Create/Share + PS` até piscar rápido) | Mesmos recursos do PS4 + botão `Mute`. |
| **DualShock 3 / Sixaxis (PS3)** | Requer **DsHidMini** | Requer **DsHidMini + BthPS3** | O driver padrão `HidUsb` do Windows bloqueia o comando HID Feature Report `0xF2` exigido pelo PS3 para começar a enviar eventos. Quando isso ocorre, o ScriptPIE detecta o controle, sinaliza `DualShock.NeedsDriver = True` e explica em `DualShock.LastError`. Após instalar o **DsHidMini** (em modo **SXS** ou **SDF**), USB e Bluetooth passam a funcionar com botões, analógicos, sensores Sixaxis e vibração. |

## Enum `DualShockModel`

| Constante | Valor | Modelo |
|---|---|---|
| `DualShockModel.Unknown` | `0` | Desconhecido / desconectado |
| `DualShockModel.DualShock3` | `1` | DualShock 3 / Sixaxis (PS3) |
| `DualShockModel.DualShock4` | `2` | DualShock 4 (PS4) |
| `DualShockModel.DualSense` | `3` | DualSense / DualSense Edge (PS5) |

## Propriedades de Estado e Identidade (Somente Leitura)

| Propriedade | Tipo | Descrição |
|---|---|---|
| `Count` | `Long` | Quantidade de controles PlayStation conectados (`0..4`) |
| `Attached` | `Boolean` | `True` quando a instância possui um slot (`1..4`) configurado |
| `Connected` | `Boolean` | `True` quando `Attached = True` e o controle do slot está conectado |
| `Index` | `Long` | Slot vinculado (`1..4`, ou `0` quando desvinculado) |
| `Model` | `Long` | Código `DualShockModel` do controle conectado |
| `ModelName` | `String` | `"DualShock 3"`, `"DualShock 4"` ou `"DualSense"` (vazio se desconectado) |
| `Name` | `String` | Nome reportado pelo dispositivo/SDL3 |
| `VID`, `PID` | `Long` | Vendor ID (`&H054C` Sony) e Product ID |
| `Wireless` | `Boolean` | `True` quando conectado via Bluetooth/sem fio |
| `Charging` | `Boolean` | `True` quando carregando |
| `Battery` | `Long` | Porcentagem de bateria (`0..100`, ou `-1` se desconhecida) |
| `HasSensors` | `Boolean` | `True` quando acelerômetro/giroscópio estão ativos |
| `HasTouchpad` | `Boolean` | `True` quando o controle possui touchpad (PS4/PS5) |
| `NeedsDriver` | `Boolean` | `True` quando um PS3 está bloqueado no driver `HidUsb` padrão do Windows |
| `LastError` | `String` | Diagnóstico textual ou aviso de driver (vazio quando ok) |

## Entradas Analógicas, Sensores e Touchpad (Somente Leitura)

- **Analógicos (`Double`, `-1.0..+1.0`):** `LeftStickX`, `LeftStickY`, `RightStickX`, `RightStickY` (em `Y`, `-1.0` = cima e `+1.0` = baixo, padronizado com `Joystick.Y`, `XInput.LeftStickY` e `Mouse.Y`).
- **Gatilhos (`Double`, `0.0..+1.0`):** `L2`, `R2`.
- **Acelerômetro (`Double`, m/s²):** `AccelX`, `AccelY`, `AccelZ` (quando `HasSensors = True`; gravidade ≈ `9.81`).
- **Giroscópio (`Double`, rad/s):** `GyroX`, `GyroY`, `GyroZ` (quando `HasSensors = True`).
- **Touchpad 2 dedos (PS4/PS5):** `Touch1Active`, `Touch1X`, `Touch1Y`, `Touch2Active`, `Touch2X`, `Touch2Y` (`X`/`Y` normalizados `0.0..1.0`).

## Botões (Somente Leitura — compatíveis com `Pressed`, `Released`, `HeldDown`, `HeldTime`)

`Cross`, `Circle`, `Square`, `Triangle`, `L1`, `R1`, `L2Button`, `R2Button`, `L3`, `R3`, `Up`, `Down`, `Left`, `Right`, `Share` (alias `Select`), `Options` (alias `Start`), `PS`, `Touchpad`, `Mute`.

## Saídas Persistentes (Vibração e Lightbar RGB)

As saídas são aplicadas de forma transacional ao final do ciclo (com rollback automático em erro capturado por `On Error`), pausadas durante pausas de depuração e zeradas automaticamente ao parar o script (`Stop`), desconectar ou chamar `Detach()`.

| Membro | Tipo / Assinatura | Descrição |
|---|---|---|
| `LeftMotor` | `Double` (`0.0..1.0`) | Motor esquerdo de baixa frequência (pesado) |
| `RightMotor` | `Double` (`0.0..1.0`) | Motor direito de alta frequência (fino) |
| `LedR`, `LedG`, `LedB` | `Long` (`0..255`) | Cor RGB da barra de luz (PS4/PS5) |
| `SetVibration(Left, Right)` | Método | Define `LeftMotor` e `RightMotor` em uma chamada |
| `StopVibration()` | Método | Zera ambos os motores (`0.0`) |
| `SetLed(R, G, B)` | Método | Define a cor RGB (`0..255`) da barra de luz |

## Métodos de Gestão de Slot

- `DualShock.DeviceConnected(Slot As Long) As Boolean` — verifica se há controle no slot `1..4` sem vincular.
- `DualShock.DeviceModel(Slot As Long) As Long` — retorna o `DualShockModel` do slot `1..4`.
- `DualShock.Attach(Slot As Long) As Boolean` — vincula a instância ao slot `1..4` (fora da faixa gera erro 5).
- `DualShock.Detach()` — remove o vínculo e libera a vibração caso esta instância estivesse controlando o slot.

## Exemplo Rápido

```basic
' Loop Principal
If DualShock.Connected Then
    If DualShock.NeedsDriver Then
        If Every(2) Then Debug.Print DualShock.LastError
    Else
        ' Vibração proporcional aos gatilhos L2/R2
        DualShock.SetVibration(DualShock.L2, DualShock.R2)

        ' Cor da barra de luz (PS4/PS5) controlada pelos botões
        If Pressed(DualShock.Cross) Then DualShock.SetLed(0, 120, 255)
        If Pressed(DualShock.Circle) Then DualShock.SetLed(255, 40, 40)
        If Pressed(DualShock.Triangle) Then DualShock.SetLed(0, 220, 90)
        If Pressed(DualShock.Square) Then DualShock.SetLed(210, 60, 220)
    End If
End If
```
