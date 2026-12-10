# API HID — Sessões, Input/Output e Feature Reports (`HID`)

O objeto integrado **`HID`** gerencia sessões de comunicação HID no Windows usando a instância padrão `HID` ou instâncias independentes (`Dim Disp As New HID` / `Public Disp As New HID`). O runtime suporta até **16 conexões HID abertas simultaneamente** entre todas as instâncias; exceder o limite encerra a execução com erro fatal `1003` (`ResourceLimit`).

Todas as conexões abertas são fechadas automaticamente em `Stop` (`F12`), erro fatal, falha de inicialização ou destruição do `Runtime`.

## Propriedades de Configuração (graváveis somente enquanto fechado)

Alterar qualquer uma destas propriedades com a conexão aberta gera erro `5`.

| Propriedade | Tipo | Padrão | Descrição |
|---|---|---|---|
| `Path` | `String` | `""` | Caminho da coleção HID (sem NUL). |
| `Access` | `String` | `"ReadWrite"` | Modo explícito de acesso: `"Read"`, `"Write"`, `"ReadWrite"` ou `"Metadata"` (normalizado na leitura). |
| `QueueReports` | `Long` | `64` | Capacidade da fila nativa por direção (`1..4096`), limitada a 4 MiB por direção. |

## Propriedades de Estado e Descritor (somente leitura)

Seguras para inspeção no **Watch** em qualquer estado; retornam `False`/`0` quando fechado.

| Propriedade | Tipo | Descrição |
|---|---|---|
| `IsOpen` | `Boolean` | `True` se a sessão está aberta. |
| `Connected` | `Boolean` | `True` se a sessão está aberta e sem falha assíncrona de transporte. |
| `Error` | `Long` | Último código Win32 (`0` se fechado ou sem erro). |
| `Available` | `Long` | Quantidade de Input Reports prontos na fila de leitura. |
| `Pending` | `Long` | Quantidade de Output Reports aguardando envio. |
| `InputReportLength` | `Long` | Tamanho completo do Input Report em bytes (incluindo Report ID), conforme descritor. |
| `OutputReportLength` | `Long` | Tamanho completo do Output Report em bytes (incluindo Report ID), conforme descritor. |
| `FeatureReportLength` | `Long` | Tamanho completo do Feature Report em bytes (incluindo Report ID), conforme descritor. |

## Métodos de Sessão e I/O

| Método | Assinatura | Descrição |
|---|---|---|
| `Open` | `HID.Open(Optional caminho As String, Optional acesso As String, Optional fila As Long)` | Aplica os argumentos informados nas propriedades correspondentes e abre a coleção HID, validando descritor e orçamento de fila. |
| `Close` | `HID.Close()` | Fecha a conexão e cancela I/O pendente. Idempotente (não gera erro se já fechado). |
| `Read` | `HID.Read(ByRef destino() As Byte, Optional offset As Long = 0) As Long` | Consome no máximo um Input Report inteiro da fila sem bloquear (`0` se vazia). Requer array `Byte()` inteiro (ou campo `Byte` de `Type` empacotado). |
| `Write` | `HID.Write(origem() As Byte, Optional offset As Long = 0) As Long` | Enfileira um Output Report inteiro (`OutputReportLength` bytes). Retorna o tamanho aceito ou `0` se a fila estiver cheia. |
| `GetFeature` | `HID.GetFeature(ByRef destino() As Byte, Optional offset As Long = 0) As Long` | Leitura síncrona de um Feature Report inteiro (`destino(offset)` indica o Report ID). Independente das filas Input/Output. |
| `SetFeature` | `HID.SetFeature(origem() As Byte, Optional offset As Long = 0) As Long` | Escrita síncrona de um Feature Report inteiro (`origem(offset)` indica o Report ID). Independente das filas Input/Output. |

## Códigos de Erro Principais

Uma sessão que perdeu comunicação retorna zero nas transferências. Consulte `Connected` e `Error`, feche e reabra o caminho redescoberto para retomar. Veja [reconexão de dispositivos](DEVICE_CONNECTIONS.md).

- `5` (`InvalidArgument`): configuração inválida, modo incompatível, Report ID não declarado ou tentativa de alterar configuração enquanto aberto.
- `9` (`Subscript`): `offset` negativo/fora dos limites ou buffer menor que o tamanho do relatório.
- `13` (`TypeMismatch`): buffer não é um array `Byte()` inteiro ou tipo de argumento incompatível.
- `52` (`BadFileNumber`): chamada a `Read`, `Write`, `GetFeature` ou `SetFeature` com a conexão fechada.
- `57` (`DeviceIo`): falha de abertura ou erro nativo sem perda de sessão confirmada. Falhas que invalidam uma sessão já aberta ficam em `Error`.
- `91` (`ObjectNotSet`): variável `Dim Disp As HID` não inicializada com `New HID` ou serviço HID ausente.
- `1003` (`ResourceLimit`, fatal): mais de 16 conexões HID abertas simultaneamente.

## Exemplo

```vb
Dim Disp As New HID
Dim TX(0 To 64) As Byte
Dim RX(0 To 64) As Byte
Dim Lidos As Long

If System.Cycle = 0 Then
    Disp.Path = CaminhoRaw
    Disp.Access = "ReadWrite"
    Disp.QueueReports = 64
    Disp.Open()
EndIf

If Disp.Connected Then
    TX(0) = 0x00
    TX(1) = 0x55
    Disp.Write(TX())
    If Disp.Available > 0 Then
        Lidos = Disp.Read(RX())
    EndIf
EndIf
```
