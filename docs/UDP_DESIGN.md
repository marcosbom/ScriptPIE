# UDP no ScriptPIE

O transporte UDP preserva a fronteira de cada datagrama. Use a instância padrão `UDP` ou declare `Dim U As New UDP`. Cada instância tem configuração e fila próprias. Para conservar a instância entre ciclos, declare `Public U As New UDP` na Inicialização ou `Static U As New UDP` no Loop.

`Listener = True` abre o socket e ativa a coleta nativa em segundo plano. `Listener = False` encerra a escuta, fecha o socket e limpa a fila. Cada datagrama entra na fila de recepção com o endereço e a porta de origem. A ordem da fila é a ordem de chegada, que pode diferir da ordem de envio.

O envio não exige listener. Com `Listener = True`, `Send` e `SendText` usam o socket já aberto, mantendo a porta de origem da escuta. Com `Listener = False`, usam um socket temporário com a configuração local da instância, liberado ao terminar a chamada. Os destinos vêm de `TargetAddress` e `TargetPort`.

```vb
// Inicialização
Udp.LocalAddress = "0.0.0.0"
Udp.LocalPort = 5000
Udp.Listener = True

// Loop Principal — P é um destino de layout fixo ou um Byte() dinâmico.
If Udp.Available() > 0 Then
    If Udp.Receive(P) Then
        // Processar P.
    End If
End If
```

## Propriedades

| Propriedade | Comportamento |
|---|---|
| `LocalAddress As String`, `LocalPort As Long` | IP e porta locais configurados antes de abrir. `0.0.0.0` vincula a todas as interfaces IPv4; `127.0.0.1` serve para teste local. Porta `0` deixa o sistema escolher. |
| `BoundPort As Long` | Porta efetiva do listener, inclusive se `LocalPort = 0`. Zero com o listener desligado; somente leitura. |
| `TargetAddress As String`, `TargetPort As Long` | Destino do próximo envio; podem mudar a qualquer momento e não são alterados pela recepção. |
| `Broadcast As Boolean` | Habilita envio para endereços de broadcast IPv4. Padrão `False`; o destino continua explícito. |
| `Listener As Boolean` | `True` abre o socket e começa a enfileirar. `False` fecha o socket e descarta os datagramas pendentes. Padrão `False`. |
| `Encoding As String` | `UTF-8` (padrão), `ANSI` (CP1252) ou `UTF-16LE`. Só afeta métodos de texto, sem acrescentar BOM ou terminador. |
| `LastSenderAddress As String`, `LastSenderPort As Long`, `LastSize As Long` | Origem e tamanho, em bytes, do último datagrama lido com sucesso. |
| `Dropped As Long` | Contador de datagramas descartados por lotação da fila local. Não mede perdas de rede. |

## Métodos

| Membro | Comportamento |
|---|---|
| `Available() As Long` | Quantidade de datagramas na fila, sem remover nenhum. |
| `Send(Dados) As Boolean` | Envia um datagrama de layout binário para `TargetAddress:TargetPort`. `True` indica aceite local, sem confirmação de entrega. |
| `Receive(ByRef Destino) As Boolean` | Retira o datagrama mais antigo. Se a fila estiver vazia, retorna `False` imediatamente e preserva o destino. |
| `SendText(Texto) As Boolean` | Codifica e envia um datagrama de texto para o destino configurado. |
| `ReceiveText(ByRef Texto) As Boolean` | Retira o próximo datagrama da mesma fila e decodifica o texto. Um datagrama vazio é válido e retorna `True`; fila vazia retorna `False` e preserva o destino. |

## Fila e layout binário

- O listener só enfileira datagramas; o Loop decide quando processá-los. Não há timeout nem espera nos métodos de recepção. O envio também não espera por disponibilidade do socket: se não puder enviar naquele momento, retorna `False`. Se houver rajadas, o script pode consumir um número limitado por ciclo. Parar o script fecha os listeners.
- Limite: 64 datagramas ou 1 MiB por fila, o que chegar primeiro. Se lotar, o novo é descartado e `Dropped` é incrementado. O contador reinicia ao ligar o listener. Máximo de 65.507 bytes por datagrama IPv4 e 64 instâncias `UDP` por runtime.
- O binário segue o [layout de arquivos](FILES_API.md): escalares fixos, `Type`, arrays de largura fixa por elemento e `String * N`. Não envia descritor, nome de tipo ou ordem de bytes alternativa. Para payload de tamanho variável, pode-se receber em `Byte()` dinâmico.
- `Type` e arrays fixos exigem o tamanho exato; arrays dinâmicos podem ser redimensionados quando o tamanho é compatível com o elemento. Validar antes de alterar o destino. Um datagrama incompatível é retirado, retorna erro e preserva o destino, para não travar a fila.

## Exemplo e verificação

Abra `examples/UDP.spie` para enviar um `Type` entre duas instâncias no mesmo computador, usando portas independentes escolhidas pelo sistema. A suíte `udp_loopback` cobre envio e recepção, FIFO, fila vazia e cheia, dados binários, texto, origem e encerramento.
