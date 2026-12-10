# Objeto `Bluetooth` — pareamento nativo e Wii Remote sem adaptador

O objeto integrado `Bluetooth` usa a API nativa do Windows (`bthprops.cpl`, carregada dinamicamente, sem driver extra) para consultar o rádio local, descobrir dispositivos em segundo plano e parear **Wii Remotes** automaticamente — resolvendo o problema do PIN binário invertido exigido pelo Windows nos modos **SYNC** e **1+2**.

Todas as operações demoradas (`StartScan`, `PairWiimote`, `Pair`) executam em **segundo plano**, sem travar o Loop Principal (60 FPS).

---

## Propriedades (somente leitura, também no Watch)

| Propriedade | Tipo | Descrição |
|---|---|---|
| `Bluetooth.Available` | `Boolean` | `True` se houver um adaptador Bluetooth ativo no Windows. |
| `Bluetooth.RadioName` | `String` | Nome do rádio Bluetooth local (ex.: `"Generic Bluetooth Radio"`). |
| `Bluetooth.RadioAddress` | `String` | Endereço MAC local no formato `"AA:BB:CC:DD:EE:FF"`. |
| `Bluetooth.Busy` | `Boolean` | `True` enquanto uma varredura ou pareamento estiver rodando. |
| `Bluetooth.Status` | `String` | `"Unavailable"`, `"Idle"`, `"Scanning"`, `"Pairing"`, `"Done"` ou `"Error"`. |
| `Bluetooth.LastMessage` | `String` | Mensagem legível de progresso/resultado (ideal para exibir na `Gui`). |
| `Bluetooth.LastError` | `String` | Diagnóstico técnico da última falha (vazio quando sem erro). |
| `Bluetooth.Count` | `Long` | Quantidade de dispositivos na lista atual (`1..Count`). |

---

## Métodos

| Método | Assinatura | Descrição |
|---|---|---|
| `Refresh` | `Bluetooth.Refresh()` | Atualiza imediatamente a lista de dispositivos lembrados/conectados no Windows. |
| `StartScan` | `Bluetooth.StartScan(Optional TimeoutSeconds As Long = 8) As Boolean` | Inicia varredura ativa de dispositivos próximos em segundo plano (`1..60` s). |
| `StopScan` | `Bluetooth.StopScan()` | Cancela a busca ou o pareamento em andamento. |
| `Name` | `Bluetooth.Name(Indice As Long) As String` | Nome do dispositivo no índice base 1 (fora de `1..Count` gera Erro 9). |
| `Address` | `Bluetooth.Address(Indice As Long) As String` | Endereço MAC do dispositivo no índice base 1. |
| `Connected` | `Bluetooth.Connected(Indice As Long) As Boolean` | Indica se o dispositivo está conectado agora. |
| `Remembered` | `Bluetooth.Remembered(Indice As Long) As Boolean` | Indica se está salvo/pareado no Windows. |
| `Authenticated` | `Bluetooth.Authenticated(Indice As Long) As Boolean` | Indica se está autenticado. |
| `ClassOfDevice` | `Bluetooth.ClassOfDevice(Indice As Long) As Long` | Código Bluetooth CoD (Wiimote = `0x002504`). |
| `PairWiimote` | `Bluetooth.PairWiimote(Optional Mode As String = "Auto", Optional TimeoutSeconds As Long = 15) As Boolean` | Busca continuamente um Wii Remote (`RVL-CNT-01`, `-TR`, clones) e injeta automaticamente o PIN binário correto + ativa o serviço HID. |
| `Pair` | `Bluetooth.Pair(Address As String, Optional Pin As String = "") As Boolean` | Pareamento Bluetooth genérico pelo MAC com PIN opcional. |
| `EnableHid` | `Bluetooth.EnableHid(Address As String) As Boolean` | Reativa o driver HID (`00001124-...`) em um dispositivo já pareado. |
| `Remove` | `Bluetooth.Remove(Address As String) As Boolean` | Remove/despareia um dispositivo pelo endereço MAC. |
| `RemoveWiimotes` | `Bluetooth.RemoveWiimotes() As Long` | Remove todos os Wii Remotes lembrados no Windows (limpa pareamentos presos). |

---

## Diferença entre `SYNC` e `1 + 2` no Wii Remote

- **Botão vermelho `SYNC`** (atrás da tampa de pilhas) — **Pareamento permanente**:
  - Usa como PIN os **6 bytes do MAC do adaptador Bluetooth do PC (host) invertidos**.
  - Grava o PC na memória do controle. Depois de sincronizado uma vez, basta apertar **qualquer botão** (ex.: `A`) e o Wiimote reconecta sozinho!
- **Botões `1 + 2`** — **Conexão temporária**:
  - Usa como PIN os **6 bytes do MAC do próprio Wiimote invertidos** (ou conexão HID direta).
  - Conecta sem gravar na flash do controle (ao desligar, é preciso apertar `1 + 2` novamente).

Com `Bluetooth.PairWiimote("Auto", 20)`, o usuário só precisa clicar em **Sincronizar** e depois apertar **SYNC** ou **1+2** — o ScriptPIE tenta o PIN de `SYNC` primeiro (MAC do adaptador local) e, se o controle estiver em `1+2`, alterna automaticamente para o PIN do próprio controle (e ainda faz fallback de HID direto quando necessário).

---

## Exemplo completo

Veja o projeto pronto em **`examples/Wiimote_Bluetooth_Volante.spie`**: abre uma janela `Gui` com os botões **Sincronizar Wiimote** e **Fechar Assistente**, explica `SYNC` vs `1+2`, acompanha o pareamento em tempo real e transforma o Wiimote em um volante suave no `VirtualJoy`.
