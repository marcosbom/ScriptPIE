# API `Wiimote` no ScriptPIE

O ScriptPIE oferece suporte nativo para até 4 controles Wii Remote com slots físicos de 1 a 4 operando diretamente sobre HID (`VID 0x057E`, `PID 0x0306` / `0x0330`), compatível de forma transparente com:

- **Mayflash DolphinBar (Modo 4)** — mapeamento determinístico por caminho (`MI_00` → slot 1 até `MI_03` → slot 4).
- **Bluetooth nativo do Windows** — descoberta automática e reaproveitamento estável de slot por caminho da interface.

Os dispositivos Wiimote são filtrados automaticamente da enumeração de `Joystick` (SDL3) para evitar duplicação ou conflito de acesso.

`Wiimote` vem vinculado ao slot físico 1. Para controlar outro slot, crie `Dim Controle As New Wiimote` e chame `Controle.Attach(3)`. Instâncias novas começam desvinculadas. `Attach(Slot)` retorna o estado da conexão naquele momento e mantém o vínculo mesmo com o slot vazio; `Detach()` desfaz o vínculo. `Attached` indica o vínculo e `Index` informa o slot (`0` quando desvinculado).

`Wiimote.Count` conta os controles conectados e `Wiimote.DeviceConnected(Slot)` consulta um slot sem trocar o vínculo. Os slots não são renumerados ao desconectar um controle. Instâncias vinculadas ao mesmo slot observam a mesma captura HID. As atribuições de LED e vibração são dirigidas ao slot vinculado no momento da escrita e só chegam ao dispositivo depois que o ciclo termina com sucesso.

Exemplo com a instância padrão no slot 1 e outra no slot 3:

```vb
// Inicialização
Public Controle As New Wiimote
Controle.Attach(3)
```

```vb
// Loop
Wiimote.Rumble = Wiimote.A
If Controle.Connected Then
    Controle.Led3 = True
    If Pressed(Controle.Nunchuk.Z) Then Debug.Print(Controle.MotionPlus.Yaw)
End If
```

## Filosofia de Dados Brutos (Modo `0x37`)

O backend gerencia toda a comunicação assíncrona em segundo plano:

1. Handshake automático não bloqueante (`0x15` status → inicialização da câmera IR em modo básico de 10 bytes → detecção e ativação do MotionPlus em passthrough `0x05` ou fallback para Nunchuk → leitura de `UniqueId` na EEPROM `0x16E0` → ativação contínua do **Report Mode `0x37`**).
2. Watchdog e reconexão automática caso o controle entre em repouso ou desconecte.
3. Entrega **dados brutos** ao script — filtros, calibração de offset, compensação de roll e fusão de sensores ficam integralmente sob controle do usuário no script.

A desconexão de um Wii Remote não interrompe o Loop. Enquanto `Connected = False`, o script deve colocar as saídas que dependem dele em estado neutro. `Wiimote_Volante.spie` neutraliza o vJoy nesse caso e recentraliza quando o controle volta ao slot.

Leituras e escritas de memória retornam a quantidade já transferida se o controle cair no meio da operação (`0` se nada foi transferido). `SetIRSensitivity()` não atua em um slot ausente.

## Propriedades de `Wiimote`

### Estado e Identidade (Somente Leitura)
| Propriedade | Tipo | Descrição |
|---|---|---|
| `Connected` | `Boolean` | `True` após concluir o handshake e enquanto houver tráfego ativo |
| `HasNunchuk` | `Boolean` | `True` quando há Nunchuk conectado (direto ou via passthrough do MotionPlus) |
| `HasMotionPlus` | `Boolean` | `True` quando o MotionPlus foi detectado e ativado em modo `0x05` |
| `Battery` | `Long` | Nível bruto de bateria do relatório `0x20` (`0..255`) |
| `Status` | `Long` | Flags brutas de status do relatório `0x20` |
| `LastError` | `Long` | Último código de erro de leitura/escrita de memória (`0` = sucesso) |
| `UniqueId` | `Long` | CRC-16 da EEPROM `0x16E0` (`0..65535`) para identificação pelo script |
| `VID`, `PID` | `Long` | Vendor ID (`0x057E`) e Product ID (`0x0306` / `0x0330`) |
| `Path` | `String` | Caminho da interface HID no Windows |

### Botões Principais (Somente Leitura, compatíveis com `Pressed`/`Released`/`HeldTime`)
`A`, `B`, `One`, `Two`, `Plus`, `Minus`, `Home`, `Up`, `Down`, `Left`, `Right` (`Boolean`).

### Acelerômetro Bruto (10 bits)
`AccelX`, `AccelY`, `AccelZ` (`Long`, faixa `0..1023`).
Para obter apenas o byte mais significativo (8 bits), use `Wiimote.AccelX >> 2`.

### Câmera IR (4 Pontos, Modo Básico 10 bytes)
- `Dot1Vis`..`Dot4Vis` (`Boolean`)
- `Dot1X`..`Dot4X` (`Long`, `0..1023`; `1023` quando invisível)
- `Dot1Y`..`Dot4Y` (`Long`, `0..767`; `1023` quando invisível)

### Subobjeto `Wiimote.Nunchuk` (Somente Leitura)
- `JoyX`, `JoyY` (`Long`, `0..255`)
- `AccelX`, `AccelY`, `AccelZ` (`Long`, 10 bits, `0..1023`)
- `C`, `Z` (`Boolean`, compatíveis com `Pressed`/`Released`/`HeldTime`)

### Subobjeto `Wiimote.MotionPlus` (Somente Leitura)
- `Yaw`, `Roll`, `Pitch` (`Long`, 14 bits, `0..16383`)
- `YawSlow`, `RollSlow`, `PitchSlow` (`Boolean`, indica modo de alta precisão)

### Saídas Graváveis por Ciclo
- `Rumble` (`Boolean`) — vibração; liberada automaticamente quando não atribuída como `True`, ao parar (`Stop`) ou em erro.
- `Led1`..`Led4` (`Boolean`) — LEDs do controle. Enquanto o script não atribuir LEDs, o backend acende o LED padrão do slot (`1..4`).

## Métodos de `Wiimote`

Todos os métodos de I/O são excluídos do orçamento de 15 ms do interpretador BASIC e são proibidos em threads `Worker`.

- `Wiimote.SetIRSensitivity(nivel As Long)` — ajusta sensibilidade da câmera IR (`1..7`, padrão `7`). Fora da faixa gera erro 5.
- `Wiimote.ForceRestart()` — reinicia imediatamente a máquina de estados e o handshake do slot.
- `Wiimote.ReadEEPROM(endereco As Long, ByRef destino() As Byte, quantidade As Long, Optional offset As Long = 0) As Long` — lê bytes da EEPROM (`0x0000..0x16FF`) em blocos de até 16 bytes.
- `Wiimote.WriteEEPROM(endereco As Long, origem() As Byte, quantidade As Long, Optional offset As Long = 0) As Long` — grava bytes na EEPROM (`0x0000..0x16FF`).
- `Wiimote.ReadRegister(endereco As Long, ByRef destino() As Byte, quantidade As Long, Optional offset As Long = 0) As Long` — lê registradores (`0x000000..0xFFFFFF`, ex: `0xA40020` para calibração de extensão).
- `Wiimote.WriteRegister(endereco As Long, origem() As Byte, quantidade As Long, Optional offset As Long = 0) As Long` — grava registradores (`0x000000..0xFFFFFF`).
