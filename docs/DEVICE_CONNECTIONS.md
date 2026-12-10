# Dispositivos removíveis e reconexão

A remoção de um dispositivo de entrada não encerra o Loop. O script pode consultar o estado e decidir quais saídas precisam voltar ao neutro.

| Objeto | Consulta | Ao desconectar |
| --- | --- | --- |
| `Keyboard`, `Mouse` | `Connected` | Indica se o Windows enumera ao menos um dispositivo Raw Input daquele tipo. O estado de um dispositivo removido deixa de contribuir para o agregado. |
| `Joystick` | `Attached`, `Connected`, `Index` | A instância padrão nasce em `Attach(1)` (1º controle conectado) e `As New Joystick` nasce desvinculado; quando ausente mantém valores neutros e retoma ao reconectar segundo o alvo configurado (`Index`, `VID`/`PID` ou `Path`). |
| `XInput` | `Attached`, `Connected`, `Index` | A instância padrão nasce em `Attach(1)` (slot 1) e `As New XInput` nasce desvinculado até `Attach(1..4)`; desconexão zera motores e mantém valores neutros até o controle religar. |
| `WiimoteN` | `Connected` | O backend monitora e restaura a conexão. O sinal volta depois do handshake. |
| `Serial`, `HID` | `Connected`, `IsOpen`, `Error` | Uma sessão perdida pode continuar `IsOpen` até `Close()`, mas fica com `Connected = False` e preserva o diagnóstico em `Error`. Transferências na sessão perdida retornam zero (`Serial.ReadText` retorna vazio) e não reutilizam a fila antiga. |
| `VirtualJoy` | `Connected`, `Attached`, `LastError` | `Connected` equivale a `Attached`; falha de publicação invalida a posse, preservando o diagnóstico. |

Para reconectar uma sessão Serial/HID, feche a sessão antiga, redescubra o COM ou o caminho HID e abra de novo. Abertura explícita de um caminho ausente ainda pode falhar, assim como transferências em uma sessão que o próprio script fechou e argumentos inválidos.

Exemplo: `Wiimote_Volante.spie` usa `Wiimote.Connected` para neutralizar o vJoy enquanto o controle estiver fora e recalibrar após a reconexão.
