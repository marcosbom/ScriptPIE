# Controle físico (`Joystick` padrão, `As New Joystick` e identidade)

`Joystick` é o objeto integrado padrão para controles físicos (SDL3) e também o tipo para declarar instâncias independentes com `As New Joystick`, seguindo o mesmo modelo unificado de `VirtualJoy`:

- **`Joystick` padrão:** nasce automaticamente vinculado (`Attached = True`) ao **1º controle físico conectado** (`Index = 1`), independentemente de `Path`, `VID` ou `PID`. Se o primeiro controle for trocado por outro modelo ou desconectado e reconectado, `Joystick` acompanha o controle que estiver na posição 1.
- **`As New Joystick`:** nasce desvinculado (`Attached = False`, `Connected = False`, `Index = 0`) até o script chamar `Attach(Index)`, `AttachById(VID, PID [, Occurrence = 1])` ou `AttachByPath(Path)`.
- **Inventário global:** acessível em `Joystick` (ou qualquer instância) sem alterar vínculos.

## Vínculo (`Attach` / `Detach`) e inventário

| Membro | Tipo / Assinatura | Semântica |
|---|---|---|
| `Count` | `Long` | Quantidade de controles físicos conectados no snapshot atual (vJoy e Wiimote filtrados). |
| `DeviceName(Index)` | `String` | Nome SDL do controle na posição 1-based `Index` (`""` se fora da faixa). |
| `DeviceVID(Index)` | `Long` | Vendor ID (0..65535) da posição `Index`. |
| `DevicePID(Index)` | `Long` | Product ID (0..65535) da posição `Index`. |
| `DevicePath(Index)` | `String` | Caminho da interface/coleção da posição `Index`. |
| `DeviceSerial(Index)` | `String` | Número de série da posição `Index` (quando informado pelo SDL). |
| `DeviceHasFFB(Index)` | `Boolean` | `True` quando o controle na posição `Index` anuncia Force Feedback no DirectInput. |
| `Attach(Index)` | `Boolean` | Vincula dinamicamente à posição 1-based `Index` (`Index >= 1`), independente de `Path`/`VID`/`PID`. Retorna `True` se houver controle nessa posição no momento; mantém o vínculo ativo mesmo se desconectar e reconectar depois. |
| `AttachById(VID, PID [, Occurrence = 1])` | `Boolean` | Vincula à `Occurrence`-ésima unidade conectada com o par `VID`/`PID`. |
| `AttachByPath(Path)` | `Boolean` | Vincula a uma coleção física específica pelo `Path` exato. |
| `Detach()` | `Sub` | Remove o vínculo (`Attached = False`, `Connected = False`, `Index = 0`) e libera eventual sessão DirectInput de `FFB`. |

## Estado, identidade e leituras da instância

As propriedades abaixo são somente leitura e refletem o controle atualmente resolvido pelo vínculo da instância:

| Propriedade | Tipo | Valor |
|---|---|---|
| `Attached` | `Boolean` | `True` quando a instância possui um alvo configurado (`Attach*` ou `Joystick` padrão). |
| `Connected` | `Boolean` | `True` quando `Attached = True` e o controle alvo está fisicamente conectado neste ciclo. |
| `Index` | `Long` | Posição 1-based atual do controle conectado (`0` quando desvinculado ou desconectado). |
| `LastError` | `String` | Diagnóstico da última operação de vínculo (vazio quando ok). |
| `Name` | `String` | Nome do controle informado pelo SDL. Pode ser igual em várias unidades. |
| `VID` | `Long` | Identificador de fabricante de 16 bits (0 a 65535). |
| `PID` | `Long` | Identificador de produto de 16 bits (0 a 65535). |
| `Path` | `String` | Caminho da interface/coleção fornecido pelo SDL. É opaco e pode mudar após trocar de porta, firmware ou driver. |
| `SerialNumber` | `String` | Série fornecida pelo SDL. Pode não estar disponível ou ser igual entre coleções de um mesmo dispositivo. |
| `HasFFB` | `Boolean` | `True` quando o controle físico anuncia suporte a Force Feedback no DirectInput. Ver [`FFB_DESIGN.md`](FFB_DESIGN.md). |
| `AxisCount`, `ButtonCount` | `Long` | Quantidade de eixos e botões expostos pelo controle conectado. |
| `X`, `Y`, `Z`, `Rx`, `Ry`, `Rz`, `POV`, `Axis1`..`Axis99` | `Double` | Leituras de eixos (`-1..+1`) e chapéu (`-1` neutro ou graus). |
| `Button1`..`Button128` | `Boolean` | Estado dos botões; compatíveis com `Pressed`, `Released`, `PressCount`, `ReleaseCount`, `HeldTime` e `HeldDown` (inclusive em instâncias `As New Joystick` e dentro de `With`). |
| `FFB` | `FfbOutput` | Subobjeto de saída Force Feedback DirectInput vinculado à instância. |

Quando `Connected = False`, textos retornam `""`, IDs/eixos retornam `0`, `POV` retorna `-1` e botões retornam `False`.

`Name` e o par `VID`/`PID` reconhecem um modelo, não uma unidade física. Para escolher uma unidade específica, use `AttachById` com `Occurrence` (ou inspecione `DeviceSerial`) ou `AttachByPath` com o `Path` observado. Dispositivos vJoy (`VID 1234`, `PID BEAD`) e Wii Remote (`057E:0306` / `0330`) são filtrados automaticamente da enumeração SDL3 no backend.

```vb
// Inicialização
Public Pad2 As New Joystick
Pad2.Attach(2)

// Loop Principal
If Joystick.Connected And Joystick.VID = 0x2341 And Joystick.PID = 0x8037 Then
    Debug.Print(Joystick.Name)
    Debug.Print(Joystick.Path)
End If

If Pad2.Connected And Pressed(Pad2.Button1) Then
    Debug.Print("P2 apertou botão 1")
End If
```

Veja [`examples/Joystick_Identidade.spie`](../examples/Joystick_Identidade.spie) para inspecionar o inventário sem publicar saídas. `pie_joystick_tests.exe` cobre o modelo `Attach`/`Detach`/temporal no Core e `pie_joystick_identity_tests.exe` cobre múltiplos controles virtuais de mesmo modelo (a opção `--bench` verifica os quatro caminhos num Arduino com o firmware externo `DEVICE_TEST`).
