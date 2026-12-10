# API HID — Enumeração e Metadados (`HID`)

O ScriptPIE disponibiliza o objeto integrado **`HID`** para enumeração e consulta de coleções HID no Windows, com instância padrão `HID` e instâncias independentes criadas com `Dim Disp As New HID` (ou `Public Disp As New HID`).

## Métodos de Enumeração e Metadados

| Método | Assinatura | Descrição |
|---|---|---|
| `Devices` | `HID.Devices(Optional VID As Long = -1, Optional PID As Long = -1) As String()` | Enumera coleções HID presentes no Windows e retorna array `String()` ordenado e deduplicado com os caminhos das coleções. `-1` (ou omitido) aceita qualquer valor; `0..65535` filtra exatamente (inclusive `0`). |
| `Name` | `HID.Name(caminho As String) As String` | Nome do produto no snapshot atual (`""` se não encontrado). |
| `Manufacturer` | `HID.Manufacturer(caminho As String) As String` | Fabricante do dispositivo no snapshot atual (`""` se ausente/não encontrado). |
| `SerialNumber` | `HID.SerialNumber(caminho As String) As String` | Número de série do dispositivo no snapshot atual (`""` se ausente/não encontrado). |
| `VID` | `HID.VID(caminho As String) As Long` | Vendor ID `0..65535` ou `-1` se indisponível/não encontrado. |
| `PID` | `HID.PID(caminho As String) As Long` | Product ID `0..65535` ou `-1` se indisponível/não encontrado. |
| `UsagePage` | `HID.UsagePage(caminho As String) As Long` | Usage Page `0..65535` da coleção ou `-1` se indisponível/não encontrado. |
| `Usage` | `HID.Usage(caminho As String) As Long` | Usage `0..65535` da coleção ou `-1` se indisponível/não encontrado. |

## Regras de Snapshot

- A comparação de `caminho` nos métodos de metadados é insensível a maiúsculas/minúsculas.
- Se nenhum método `Devices()` tiver sido chamado ainda, a primeira consulta de metadados executa `Devices(-1, -1)` automaticamente.
- Uma falha em `Devices()` (filtro fora de `-1..65535` → erro `5`, ou erro do Windows → erro `57`) preserva o snapshot anterior e participa de `On Error Resume Next`.
- O tempo nativo de enumeração não consome o orçamento de 15 ms do ciclo BASIC.
- `HID` não está disponível dentro de uma tarefa executada por `Thread`.

## Exemplo

```vb
Const FiltroVID As Long = 0x2341
Const FiltroPID As Long = 0x8037
Dim Caminhos() As String
Dim Caminho As String

If System.Cycle = 0 Then
    Caminhos = HID.Devices(FiltroVID, FiltroPID)
    For Each Caminho In Caminhos
        Debug.Print(HID.Name(Caminho) & " | Page=" & (String)HID.UsagePage(Caminho) & " Usage=" & (String)HID.Usage(Caminho))
    Next Caminho
EndIf
```

Para abertura de sessão e transferência de Input, Output e Feature Reports, consulte [HID_IO_API.md](HID_IO_API.md).
