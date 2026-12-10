# Serial — Objeto integrado

`Serial` é o objeto integrado de transporte de bytes para portas COM do sistema: RS232 nativa, USB–serial, CDC e outros drivers compatíveis com a API COM do Windows. Não há protocolo, VID/PID, firmware ou placa exigidos.

Assim como `Stream`, `Profile`, `Http`, `Json`, `Split` e `Regex`, existe uma instância padrão `Serial` e suporte a múltiplas instâncias independentes com `Dim Com As New Serial` (ou `Public Com As New Serial` na aba de Inicialização).

## Enumeração

```vb
For Each Nome As String In Serial.Ports()
    Debug.Print(Nome & " - " & Serial.PortDescription(Nome))
    Debug.Print(Serial.PortId(Nome))
Next Nome
```

- `Serial.Ports() As String()`: atualiza o snapshot de portas COM do Windows ordenado pelo número e retorna um array dinâmico `String()` (ex: `"COM2"`, `"COM8"`).
- `Serial.PortDescription(porta As String) As String`: descrição amigável da porta no snapshot (sem distinção de caixa; aceita prefixo `\\.\`; retorna `""` se ausente).
- `Serial.PortId(porta As String) As String`: identidade PnP da porta no snapshot (fallback para o nome COM; retorna `""` se ausente).

O primeiro acesso a `PortDescription` ou `PortId` também atualiza o snapshot se `Ports()` ainda não tiver sido chamado. Enumerar não abre portas nem altera DTR/RTS.

## Propriedades

### Configuração (graváveis antes de `Open`)

| Propriedade | Tipo | Padrão | Regras |
|---|---|---|---|
| `Port` | `String` | `""` | Nome COM (ex: `"COM8"` ou `"\\.\COM12"`) |
| `Baud` | `Long` | `9600` | `1..4000000` |
| `DataBits` | `Long` | `8` | `5..8` |
| `Parity` | `String` | `"None"` | `"None"`, `"Odd"`, `"Even"`, `"Mark"`, `"Space"` |
| `StopBits` | `Double` | `1` | `1`, `1.5` (requer 5 bits) ou `2` (requer 6..8 bits) |
| `FlowControl` | `String` | `"None"` | `"None"`, `"RTSCTS"`, `"XONXOFF"` |
| `Dtr` | `Boolean` | `True` | Também pode ser alterada com a porta aberta (efeito imediato no hardware) |
| `Rts` | `Boolean` | `True` | Também pode ser alterada com a porta aberta; rejeitada em modo `RTSCTS` |

Alterar `Port`, `Baud`, `DataBits`, `Parity`, `StopBits` ou `FlowControl` com a porta aberta gera erro `5`. A restrição cruzada entre `DataBits` e `StopBits` é validada em `Open()`, permitindo configurar as propriedades em qualquer ordem.

### Estado (somente leitura, visíveis no Watch)

| Propriedade | Tipo | Descrição |
|---|---|---|
| `IsOpen` | `Boolean` | `True` enquanto esta instância mantiver uma porta aberta |
| `Connected` | `Boolean` | `True` quando aberta e sem falha assíncrona detectada (não representa DSR/CTS) |
| `Error` | `Long` | Primeiro código Win32 de falha assíncrona, ou `0` (não altera `Err.LastDllError`) |
| `Available` | `Long` | Bytes já coletados na fila RX (consulta viva; `0` quando fechada) |
| `Pending` | `Long` | Bytes na fila TX ainda não confirmados ao driver (`0` quando fechada) |

## Métodos de sessão e I/O

```vb
Dim Com As New Serial
Com.Port = "COM8"
Com.Baud = 115200
Com.DataBits = 8
Com.Parity = "None"
Com.StopBits = 1
Com.Open()

// Ou forma curta (sobrescreve Port e Baud antes de abrir):
Serial.Open("COM8", 115200)
```

- `Open(Optional porta As String, Optional baud As Long)`: abre exclusivamente a porta COM. Até **16 portas abertas simultaneamente** somando a instância padrão e instâncias `New Serial`. Abrir uma instância já aberta gera erro `5`.
- `Close()`: cancela I/O pendente, encerra o worker e libera o handle COM. É idempotente (chamar fechada não gera erro). Parar a execução, erro fatal ou falha na Inicialização fecham todas as portas automaticamente.
- `Read(ByRef destino() As Byte, Optional quantidade As Long = -1, Optional offset As Long = 0) As Long`: consome bytes disponíveis da fila RX sem bloquear. Aceita arrays `Byte()` e campos `Byte` fixos de `Type`. `offset` é base 0 em bytes desde `LBound`; altera apenas os bytes recebidos.
- `Write(origem() As Byte | origem As String, Optional quantidade As Long = -1, Optional offset As Long = 0) As Long`: enfileira bytes na fila TX (65536 bytes) sem bloquear; pode aceitar parcialmente ou retornar `0`. Com `String`, envia os bytes exatos de `Option String Code`, sem NUL ou quebra de linha adicionais.
- `ReadText(Optional maxBytes As Long = -1) As String`: atalho não bloqueante que lê bytes disponíveis da fila RX como `String` na codificação do script. Em `Option String Code ANSI`, lê até `maxBytes` bytes de 8 bits; em `Option String Code Unicode`, lê sempre uma quantidade par de bytes (UTF-16LE) para nunca partir uma unidade ao meio. Retorna `""` se não houver dados completos.

## Erros

Uma porta que perdeu comunicação retorna zero nas operações de bytes e texto vazio em `ReadText`. Consulte `Connected` e `Error`; `Close()` permite redescobrir e reabrir a porta. Veja [reconexão de dispositivos](DEVICE_CONNECTIONS.md).

| Código | Significado |
|---|---|
| `5` | configuração/argumento inválido, alteração de configuração com porta aberta, reabertura ou RTS em modo `RTSCTS` |
| `9` | faixa de buffer inválida em `Read`/`Write` ou `maxBytes < -1` em `ReadText` |
| `13` | tipo incompatível |
| `52` | operação de I/O (`Read`, `Write`, `ReadText`) em instância `Serial` fechada |
| `57` | falha de abertura ou erro nativo sem perda de sessão confirmada; descrição inclui o código Win32 |
| `91` | serviço serial indisponível no backend ou variável `As Serial` não inicializada |
| `1003` | limite de 16 portas abertas simultaneamente (ou 64 instâncias `Serial`) |
