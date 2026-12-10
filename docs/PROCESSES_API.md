# Processes e Process

`Processes` é o serviço integrado de descoberta. `Process` mantém o acompanhamento de um processo. Use a instância padrão `Process`, `Dim App As New Process` ou `Dim App As Process` seguido de `Set App = New Process`. Os dois estão disponíveis no runtime principal.

## Processes — descoberta

| Método | Contrato |
|---|---|
| `Processes.List([Trecho As String = ""]) As Long()` | Snapshot de PIDs positivos. O filtro procura um trecho do nome do executável, sem distinguir caixa. Vazio ou omitido lista todos; sem correspondência, devolve um array vazio. |
| `Processes.Find(Trecho As String) As Long` | Primeiro PID correspondente na ordem do snapshot, ou `0` se ausente. |
| `Processes.Kill(Pid As Long [, Codigo As Long = 1]) As Boolean` | Solicita término forçado do PID indicado, sem esperar. `True` se o Windows aceitou; `False` se o processo já não estiver ativo ou ausente. `Codigo` deve caber em `DWORD` (`0..4294967295`); acesso recusado gera erro `57`. |

### Inventário

| Consulta | Retorno |
|---|---|
| `Exists(Pid) As Boolean` | O PID aparece no snapshot. `0` retorna `False`, e a presença não indica permissão para ler os detalhes. |
| `Name(Pid) As String` / `Path(Pid) As String` | Nome do executável e caminho completo, respectivamente. |
| `ParentPid(Pid) As Long` | PID do processo criador, mesmo quando já terminou. |
| `ParentName(Pid) As String` / `ParentPath(Pid) As String` | Nome e caminho do processo pai. Retornam vazio se ele estiver ausente ou se o PID tiver sido reutilizado. |
| `Threads(Pid) As Long` | Número de threads no snapshot. |
| `User(Pid) As String` | Conta como `DOMÍNIO\Usuário`, ou SID se não houver nome associado. |
| `CommandLine(Pid) As String` | Linha de comando, com aspas e argumentos, quando o Windows autoriza a consulta. |
| `CpuTimeMs(Pid) As Double` | Tempo acumulado de CPU em ms (usuário + kernel), sem amostragem implícita. |
| `CreatedAt(Pid) As Date` | Data e hora de criação em UTC. |
| `SessionId(Pid) As Long` | Sessão Windows. |
| `Memory(Pid As Long [, Tipo As Long = MemoryKind.Working]) As ULong` | Memória em bytes, conforme a medida solicitada. |

| `MemoryKind` | Medida |
|---|---|
| `Working` (padrão) | RAM residente total (`WorkingSetSize`). |
| `Private` | RAM residente privada. |
| `Shared` | Parte compartilhável da RAM residente: `Working - Private` na mesma captura. |
| `Commit` | Memória privada comprometida, esteja ou não na RAM. |

As consultas são somente leitura. PID ausente gera erro `52` nas consultas de dados; acesso recusado ou contador indisponível gera `57`. Um `Tipo` inválido gera `5`. `Private` e `Shared` exigem o contador de RAM privada residente disponibilizado pelo Windows em `PROCESS_MEMORY_COUNTERS_EX2`; um contador indisponível não é convertido em zero. As consultas são feitas na hora e duas chamadas podem refletir momentos diferentes.

```vb
Dim Pid As Long = Processes.Find("notepad")
If Pid <> 0 Then
    Debug.Print(Processes.Name(Pid))
    Debug.Print(Processes.Memory(Pid))
    Debug.Print(Processes.Memory(Pid, MemoryKind.Commit))
End If
```

## Process — lançamento e acompanhamento

| Membro | Contrato |
|---|---|
| `Executable As String` | Caminho absoluto para o próximo `Start`. |
| `Directory As String` | Diretório de trabalho para o próximo `Start`; vazio usa a pasta do executável. |
| `LaunchAccess As Long` | Máscara `ProcessAccess` para o próximo `Start` (padrão: `ProcessAccess.Control`). Aceita combinações com `Or` de `Control` (`1`), `MemoryRead` (`2`) e `MemoryWrite` (`4`), ou `Observe` (`0`). Valor fora de `0..7` gera erro `5`. Não muda o acesso do vínculo atual e não é usado por `Open`. |
| `Start([Argumentos() As String]) As Long` | Inicia diretamente, sem shell e sem esperar, e devolve o PID. Aceita até 1.024 argumentos; a linha de comando, depois de acrescentar as aspas, tem limite de 32.766 unidades UTF-16 sem o terminador. |
| `Open(Pid As Long [, Access As Long = ProcessAccess.Observe]) As Boolean` | Acompanha um processo existente com a máscara `ProcessAccess` informada (`Observe`, `Control`, `MemoryRead`, `MemoryWrite`, combináveis com `Or`). `False` se o PID não existir; acesso recusado gera erro `57`. Não altera `Executable` ou `Directory`. |
| `Affinity As ULong` | Lê a máscara de CPUs do processo vinculado. Alterar requer `ProcessAccess.Control` selecionado no lançamento ou na abertura. |
| `Pid As Long` | PID acompanhado, ou `0` se não houver. Somente leitura. |
| `Running As Boolean` | `True` enquanto o processo acompanhado estiver ativo. `False` se não houver processo ou se ele já terminou. Somente leitura. |
| `ExitCode As Long` | Código do processo acompanhado depois que ele termina. Se ainda estiver ativo ou não houver acompanhamento, gera erro `52`. O código `259` é válido. Somente leitura. |
| `Close() As Boolean` | Libera o handle sem terminar o processo. `False` se não havia acompanhamento. |
| `Kill() As Boolean` | Solicita o término de um processo lançado por esta instância com acesso `Control`, usando o código `1`, sem esperar. `False` se não houver vínculo ou se o processo lançado já terminou. Um vínculo criado por `Open` gera erro `52`; lançamento com `Observe` e ainda ativo gera `57`. |

`Start` e `Open` não substituem um processo ativo. Chame `Close` antes de trocar de alvo. Falhas de lançamento ou abertura preservam o acompanhamento anterior. Até 64 instâncias por runtime, incluindo a padrão. Parar o script ou liberar a última referência à instância também libera o handle, sem encerrar o processo. O PID pode permanecer em `Pid` depois que o processo termina, até `Close` ou outro vínculo.

### Ramo `Memory`

`Memory` usa o vínculo da própria instância e aparece no autocomplete após `Process.` ou `App.`. Não é um tipo ou valor independente: `Dim M As New Process.Memory` e `Set M = App.Memory` são inválidos.

| Membro | Contrato |
|---|---|
| `Memory.PointerSize As Long` | Largura dos ponteiros no processo vinculado: `4` ou `8` bytes. Somente leitura, disponível com `Observe` ou `Control`. Sem vínculo ou após o término gera erro `52`; arquitetura não reconhecida ou consulta recusada gera erro `57`. |
| `Memory.ModuleBase([Nome As String = ""]) As ULong` | Endereço base do módulo (case-insensitive) ou do executável principal quando `Nome` for omitido/vazio. Retorna `0` se o módulo não existir. Suporta alvos 32 bits (WOW64) e 64 bits. Requer `MemoryRead`. |
| `Memory.ModuleSize([Nome As String = ""]) As ULong` | Tamanho em bytes da imagem do módulo (ou `0` se ausente). Requer `MemoryRead`. |
| `Memory.ResolvePointer(Base As ULong, Offsets() As Long) As ULong` | Resolve uma cadeia de ponteiros usando `PointerSize` (4 ou 8 bytes). Dereferencia `Base`, soma e dereferencia até o penúltimo offset e soma o último offset sem dereferenciar. Retorna `0` se qualquer ponteiro intermediário for `0`, fora da faixa ou ilegível. Requer `MemoryRead`. |
| `Memory.IsReadable(Endereco As ULong, Tamanho As Long) As Boolean` | Verifica via `VirtualQueryEx` se toda a faixa `[Endereco, Endereco + Tamanho)` está comprometida e legível no processo vinculado. Retorna `False` para endereço `0`, fora da faixa ou páginas protegidas/`NOACCESS`. Requer `MemoryRead`. |
| `Memory.ReadByte` .. `ReadULong`, `ReadFloat`, `ReadDouble` | Lê 1, 2, 4 ou 8 bytes (little-endian nativo) para `Byte`, `SByte`, `Short`, `UShort`, `Integer`, `UInteger`, `Long`, `ULong`, `Float` ou `Double`. Endereço `0`/fora da faixa gera erro `5`; falha de leitura gera erro `57`. Requer `MemoryRead`. |
| `Memory.ReadString(Endereco As ULong, MaxUnidades As Long [, Unicode As Boolean = False]) As String` | Lê texto a partir de `Endereco` até o terminador `NUL` (`0x00` em ANSI 8 bits ou `0x0000` em UTF-16LE 16 bits quando `Unicode = True`) ou até atingir `MaxUnidades` (sem incluir o `NUL`), respeitando fronteira de página e o limite de 1 MiB. Requer `MemoryRead`. |
| `Memory.ReadArray(Endereco As ULong, ByRef Destino() [, Quantidade As Long]) As Boolean` | Lê elementos contíguos da memória alvo para um array de largura fixa (`Byte`..`Double`, `Boolean`, `Type`, `String * N`). Omitir `Quantidade` lê o array inteiro. Retorna `False` sem alterar o destino se o endereço ou a leitura falhar. Requer `MemoryRead`. |
| `Memory.ReadType(Endereco As ULong, ByRef Destino) As Boolean` | Lê `SizeOf(Destino)` bytes para um `Type` gravável. Retorna `False` sem alterar o destino se o endereço ou a leitura falhar. Requer `MemoryRead`. |
| `Memory.WriteByte` .. `WriteULong`, `WriteFloat`, `WriteDouble` (`As Boolean`) | Grava o escalar na memória alvo (little-endian nativo). Retorna `True` em sucesso e `False` se endereço `0`/fora da faixa ou escrita recusada (ex.: página somente leitura). Não altera proteção de página automaticamente. Requer `MemoryWrite`. |
| `Memory.WriteArray(Endereco As ULong, Origem() [, Quantidade As Long]) As Boolean` | Grava elementos de um array de largura fixa na memória alvo. Retorna `True` em sucesso e `False` se o endereço ou a escrita falhar. Requer `MemoryWrite`. |
| `Memory.WriteType(Endereco As ULong, Valor) As Boolean` | Grava `SizeOf(Valor)` bytes de um `Type` na memória alvo. Retorna `True` em sucesso e `False` se o endereço ou a escrita falhar. Requer `MemoryWrite`. |

Todas as operações de `Process.Memory` exigem processo vinculado e ativo (erro `52` se ausente ou já encerrado) e a flag correspondente (`MemoryRead` ou `MemoryWrite`, erro `57` se ausente). O tempo de I/O é descontado do orçamento cooperativo de 15 ms.

```vb
Dim App As New Process
If App.Open(System.ProcessId, ProcessAccess.MemoryRead Or ProcessAccess.MemoryWrite) Then
    Debug.Print(App.Memory.PointerSize)
    Debug.Print(App.Memory.ModuleBase())
    App.Close()
End If
```

### Afinidade do sistema e do próprio ScriptPIE

- `Processes.SystemAffinity() As ULong` retorna a máscara de CPUs lógicas ativas do sistema, sem precisar de PID.
- `System.ProcessId As Long` retorna o PID do processo que hospeda o runtime. É somente leitura.
- `System.Affinity As ULong` lê ou altera a máscara desse processo. Em execução pela IDE, afeta o ScriptPIE inteiro, inclusive a interface e seus workers. A alteração é imediata e parar o script não restaura a máscara anterior.

O bit 0 representa a CPU lógica 0. A máscara não pode ser zero nem conter bits fora de `Processes.SystemAffinity()` (erro `5`). Sistemas com mais de um grupo de processadores ou operações recusadas pelo Windows geram erro `57`. `Process.Affinity` usa o handle já retido e exige um processo vinculado e ativo (erro `52`). Use uma variável no Watch para acompanhar o valor lido pelo script.

```vb
Dim Original As ULong = System.Affinity
If (Original And 0x01UL) <> 0 Then System.Affinity = 0x01UL
System.Affinity = Original
```

```vb
// Inicialização
Public App As New Process
Public MostrouSaida As Boolean
App.Executable = "C:\Aplicativo.exe"
App.Start()

// Loop Principal
If App.Pid <> 0 And Not App.Running And Not MostrouSaida Then
    Debug.Print(App.ExitCode)
    MostrouSaida = True
End If
```

[Processes.spie](../examples/Processes.spie) demonstra lançamento e descoberta sem abrir automaticamente um aplicativo. A suíte `processes_windows` verifica o comportamento com um executável auxiliar.
