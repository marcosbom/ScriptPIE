# VirtualJoy — joystick virtual e FFB recebido

Exemplo executável: [`examples/VirtualJoy.spie`](../examples/VirtualJoy.spie). Instalação/configuração do vJoy é externa ao ScriptPIE; o executável carrega a DLL x64 instalada no Windows quando o projeto usa `VirtualJoy`.

## Objetivo e base na DELL

Adotar a ergonomia do GlovePIE para o joystick virtual: descobrir o vJoy e seus recursos, vincular um dispositivo, publicar eixos, botões e POV e expor ao script o FFB recebido do jogo.

O script escolhe as fontes dos valores que escreve em `VirtualJoy` e como usar o FFB que lê. Um controle próprio com Arduino via Serial ou PIC18F via HID é um exemplo de composição com as APIs existentes do ScriptPIE, não um requisito do objeto.

Na DELL, driver e DLL x64 vJoy 2.1.9 responderam ao inventário. O dispositivo 1 declarou seis eixos, 16 botões e FFB. Na bancada, aceitou vínculo, publicação, neutralização e liberação; um efeito constante de magnitude 0,4 via DirectInput foi recebido, reconstruído e interrompido.

## 1. Saída virtual: `VirtualJoy` padrão e `As New VirtualJoy`

`VirtualJoy` é o objeto integrado padrão e também o tipo para declarar instâncias independentes, unificado com o modelo `Attach` / `Detach` / `Attached` de `Joystick`:

- **`VirtualJoy` padrão:** faz **auto-attach preguiçoso no dispositivo vJoy 1** no primeiro acesso a membros da instância (`X`, `Button1`, `Attached`, `Connected`, `Id`, `FFB`, `SetAxis`, etc.). Consultas apenas de inventário (`Installed`, `Available`, `Status`, `Count`, `Devices`, `DeviceStatus`, `Refresh`) **não** disparam auto-attach — assim, scripts que verificam `VirtualJoy.Available` antes de usar `Dim V1 As New VirtualJoy : V1.Attach(1)` não têm o ID 1 ocupado antecipadamente. Chamar `VirtualJoy.Attach(2)` ou `VirtualJoy.Detach()` desativa o auto-attach padrão.
- **`As New VirtualJoy`:** nasce desvinculado (`Attached = False`, `Id = 0`) e se vincula a um ID específico via `Attach(Id)`.

A IDE funciona sem vJoy. O SDK x64 opcional é carregado por caminho absoluto de instalação confiável, validando arquitetura, exports essenciais e compatibilidade com o driver.

| Membros | Semântica |
|---|---|
| `VirtualJoy.Installed`, `.Available` | `Installed`: instalação do driver detectada. `Available`: DLL utilizável e comunicação operacional com driver compatível. É possível estar disponível com zero dispositivos configurados. |
| `VirtualJoy.Status`, `.DriverVersion`, `.DllVersion` | Distinguir ausência, DLL ausente/inutilizável, driver inoperante, incompatibilidade e falha de sondagem. Versão desconhecida fica vazia. |
| `VirtualJoy.Count`, `.Devices() As Long()` | Mesmo inventário: IDs configurados em ordem crescente, inclusive ocupados. O ID não é a posição na lista. |
| `VirtualJoy.DeviceStatus(Id)`, `.Refresh()` | Distinguir ausente, livre, ocupado, pertencente a uma instância do runtime e desconhecido. `Refresh()` solicita atualização sem adquirir; a consulta ao driver fica fora do trecho crítico do Loop. |
| `Attach(Id) As Boolean` | Vincula a instância a um ID livre, na Inicialização ou no Loop. Se a instância padrão já estava no ID 1 por auto-attach e chama `Attach(2)`, libera o ID 1 e vincula ao ID 2. Retorna `False` se a posse não estiver disponível; o motivo fica em `LastError`. Após uma tentativa malsucedida, chamadas no Loop aguardam pelo menos 250 ms por ID antes de consultar o driver novamente. Um ID tem uma instância escritora. |
| `Detach([Id])`, `Reset([Id])` | Operam no ID vinculado à instância. O ID opcional tem de coincidir com o vínculo: `VirtualJoy.Detach(1)` se refere à instância padrão. `Reset` neutraliza as saídas sem perder a posse nem apagar o estado FFB recebido; `Detach` neutraliza e encerra a sessão. |
| `Id`, `Attached`, `Connected`, `LastError` | Estado do vínculo. `Connected` equivale a `Attached` e passa a `False` quando a posse se perde. |
| `HasAxis(Eixo)`, `HasButton(Index)`, `HasPov(Index)` | Consultas `Boolean` das capacidades do dispositivo vinculado. Usar `VirtualJoyAxis` para eixos; índices de botão e POV começam em 1. |
| `ButtonCount`, `PovCount`, `PovType(Index)` | Contagens e tipo de POV: `None`, `Discrete` ou `Continuous` (`VirtualJoyPovType`). |
| `X/Y/Z/Rx/Ry/Rz`, `Slider/Dial/Wheel`, `Button1…Button128`, `SetAxis(Eixo, Valor)`, `SetButton(Index, Valor)`, `SetPov(Index, Angulo)` | Propriedades graváveis para o uso direto; métodos quando o script precisa de seleção por índice ou enum. |

### Recursos opcionais

Uma escrita para um recurso reconhecido pela API, mas ausente no dispositivo vinculado, é ignorada silenciosamente. Por exemplo, `Rz = 1` é válido no script mesmo que o ID selecionado não tenha Rz. A mesma regra vale para um botão ou POV não configurado: não altera `LastError`, não interrompe o ciclo e não afeta as outras saídas. Vale tanto para propriedades quanto para `SetAxis`, `SetButton` e `SetPov`.

`HasAxis`, `HasButton` e `HasPov` leem as capacidades consultadas no vínculo, sem I/O durante o Loop. Se o recurso não existir ou a instância não estiver vinculada, retornam `False`; `PovType` retorna `None` e as contagens ficam em zero quando não há dispositivo vinculado. Perda de posse invalida essas capacidades até novo `Attach` explícito. Nomes de propriedade inválidos e erros de tipo continuam sendo diagnosticados; para um recurso presente, a escrita também valida a faixa e o formato. Falhas de sessão ou de publicação continuam visíveis nos diagnósticos do objeto.

```vb
If VirtualJoy.HasAxis(VirtualJoyAxis.Rz) Then VirtualJoy.Rz = 1
If VirtualJoy.HasButton(3) Then VirtualJoy.Button3 = Keyboard.Space
If VirtualJoy.HasPov(1) Then VirtualJoy.SetPov(1, 90)
```

Eixos normalizados em `-1..+1`, com zero convertido ao centro da faixa anunciada pelo driver; botões `Boolean`, base 1. POV virtual usa `-1` para neutro e graus no sentido horário a partir do norte: quatro posições cardeais no POV discreto e `0 <= ângulo < 360` no contínuo. As saídas começam neutras, persistem até alteração e são publicadas juntas por dispositivo (`UpdateVJD`) ao concluir um ciclo. O Watch mostra o último estado confirmado. Conferir os limites e a estrutura de envio com o SDK x64 instalado.

Uso direto da instância padrão (auto-attached no vJoy 1) no Loop Principal:

```vb
If VirtualJoy.Attached Then
    VirtualJoy.X = Joystick.X
    VirtualJoy.Y = Joystick.Y
    VirtualJoy.Button1 = Keyboard.Space
    VirtualJoy.Button2 = Mouse.LeftButton
End If
```

Ou com uma segunda instância explícita na Inicialização (`Public` mantém a instância acessível no Loop):

```vb
Public Pad2 As New Joystick
Public VJoy2 As New VirtualJoy
Pad2.Attach(2)
If VirtualJoy.Available Then VJoy2.Attach(2)
```

## 2. Estado de force feedback recebido: `VirtualJoy.FFB`

Fluxo: **jogo → vJoy → modelo de efeitos por ID → snapshot `VirtualJoy.FFB`**. O vínculo do dispositivo inicia o acompanhamento quando ele anuncia FFB. As propriedades do script e do Watch consultam o mesmo estado, sem consumir eventos. `VirtualJoy.FFB` expõe os dados recebidos; seu uso fica a cargo do script.

| Propriedade | Contrato |
|---|---|
| `Supported`, `Supports(Kind)`, `Synchronized`, `Status` | Capacidade anunciada, efeitos aceitos pelo dispositivo e validade do modelo recebido. Perda de pacotes invalida o estado até uma nova referência confiável, como um reset observado no protocolo. |
| `Enabled`, `Paused` | Estado dos atuadores e da pausa solicitado pelo jogo ao dispositivo virtual. `Paused` aqui é a pausa FFB do jogo, independente da pausa da IDE. |
| `Active`, `Gain` | Há efeito em reprodução efetiva segundo o modelo: atuadores habilitados e dispositivo FFB não pausado. `Gain` é o ganho global normalizado `0..1`. Consultar `Synchronized` antes de interpretar um valor inicial ou após perda. |
| `EffectCount`, `EffectId(Indice)`, `Effect(Id)` | Contagem de blocos conhecidos ainda alocados, inclusive os parados. `EffectId(Indice)` enumera os IDs em ordem crescente, base 1; `Effect(Id)` consulta pelo ID real do bloco, que pode ter lacunas. Um bloco ausente retorna `Exists = False`. |

### Propriedades de cada efeito

- `Exists`, `Type`, `Playing`: presença, tipo e estado de reprodução do bloco; `Playing` representa sua execução lógica, enquanto `FFB.Active` considera também os controles do dispositivo. `HasParameter(Nome)` indica se um parâmetro está disponível e se aplica ao efeito; não confundir parâmetro ausente com valor zero. Tipos ou relatórios não decodificados ficam visíveis no diagnóstico.
- `Magnitude`, `Direction`, `Duration`, `Period`, `Phase`, `Gain` e `Offset`: magnitude e offset normalizados conforme o tipo; direção e fase em graus; duração e período em ms (`Duration = -1` para efeito sem prazo); ganho do efeito em `0..1`. Ganho do efeito e ganho global são independentes.
- `Effect(Id).Condition(FfbAxis.X)` e `.Condition(FfbAxis.Y)` expõem `Present`, `CenterOffset`, `DeadBand`, `PositiveCoefficient`, `NegativeCoefficient`, `PositiveSaturation` e `NegativeSaturation` por eixo, pois mola, amortecedor e outros efeitos condicionais podem ter parâmetros diferentes em X e Y. A forma curta `Effect(Id).DeadBand` (e os atalhos de coeficiente e saturação) consulta a condição do eixo X.
- O callback do SDK é global no processo. Copiar os dados ainda válidos, encaminhar pelo ID do dispositivo e preservar a ordem de chegada em fila limitada. Aplicar o ciclo de vida dos blocos: criação/atualização, início/parada, liberação, ganho e controle do dispositivo. Nenhum BASIC roda na thread do callback. Testar atualização parcial, IDs esparsos, início solo, expiração e descarte na perda de sincronismo. Expor a coleção primeiro; uma API de eventos brutos pode ser avaliada depois.

### Resumo de força

`ForceX`, `ForceY`, `ForceMagnitude` e `ForceDirection` resumem **a força estimada no instante do snapshot**, com `ForceValid` indicando se o cálculo está completo. `ForceX` positivo aponta à direita; `ForceY` positivo, para baixo; direção `0°` aponta para cima e `90°`, para a direita. Componentes em `-1..1`, magnitude em `0..1`; magnitude zero tem direção zero por convenção. O cálculo aplica o ganho do efeito, o ganho global e limita a magnitude resultante preservando a direção.

A primeira estimativa cobre efeitos constantes sem envelope temporal. Efeitos periódicos dependem de tempo, fase, offset e envelope. Efeitos condicionais dependem também da posição e, conforme o tipo, da velocidade ou aceleração do controle. Se um efeito ativo não puder ser avaliado ou o snapshot estiver fora de sincronia, `ForceValid = False`; a coleção continua útil como diagnóstico. Um zero válido representa força resultante nula, não falta de dados.

## Publicação, pausa e limpeza

- **Vínculo:** `Attach(Id)` pode ser chamado na Inicialização e no Loop. Após perder a posse, o script pode tentar novamente quando `Attached = False`. A nova sessão parte do neutro e aceita as escritas do ciclo; o FFB volta na captura seguinte. Inventário e Watch consultam sem vincular.
- **Antes de cada ciclo:** congelar `VirtualJoy.FFB` junto com o snapshot de entradas. Feedback que chegar durante o Loop fica para a próxima captura.
- **Depois de cada ciclo válido:** publicar o quadro virtual consolidado, na mesma fronteira das saídas de teclado e mouse. Se o ciclo for descartado, descartar as alterações virtuais pendentes.
- **Pausa:** manter a última saída virtual publicada e o snapshot no depurador. O backend continua acompanhando o FFB e a próxima captura usa o estado atual.
- **F12, erro fatal, troca de projeto ou saída:** encerrar o acompanhamento FFB e neutralizar e liberar apenas os IDs vinculados pelo runtime. Se a neutralização falhar, registrar a falha e ainda tentar liberar. Perda de posse invalida a sessão e o modelo FFB correspondente.

## Sequência de entrega e verificação

1. **Descoberta:** inventário vJoy, status do SDK/driver e IDs livres/ocupados. Conferir a DELL com uma consulta do SDK sem aquisição.
2. **Saída virtual:** instância padrão (auto-attach ID 1) e `As New VirtualJoy`, `Attach`/`Detach` e mapeamento por propriedades. Verificar em `joy.cpl` ou no monitor vJoy eixos, botões e POV. Cobrir ID ocupado, duas instâncias, conflito de posse, publicação ao fim do ciclo e neutralização no Stop.
3. **Estado FFB:** validar recepção, parâmetros e ciclo de vida da coleção com uma fonte DirectInput em dispositivo configurado para FFB. Conferir ordenação, validade após overflow e congelamento do snapshot. Em seguida, validar o resumo com forças constantes conhecidas antes de estimar outros tipos.

Referência técnica: [vJoy — header da interface](https://github.com/jshafer817/vJoy/blob/master/inc/vjoyinterface.h).
