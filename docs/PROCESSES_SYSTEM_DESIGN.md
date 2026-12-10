# Processes — proposta de inventário e controle do sistema

`Processes.List` e `Processes.Find` são snapshots de descoberta. A instância `Process` vincula o alvo com `Start` ou `Open(Pid)`, conforme [PROCESSES_API.md](PROCESSES_API.md).

O inventário por PID e a afinidade estão disponíveis conforme o contrato em [PROCESSES_API.md](PROCESSES_API.md). A distinção entre descoberta global e controle por instância orienta as próximas assinaturas.

## Inventário e identificação

| Método proposto | Contrato |
|---|---|
| `Processes.List([Trecho As String = ""]) As Long()` | Devolve os PIDs do snapshot. Se informado, procura o trecho em qualquer posição do nome do executável, sem distinguir caixa. Trecho vazio lista todos os processos com PID positivo. |
| `Processes.Find(Trecho As String) As Long` | Mesmo filtro; devolve o primeiro PID na ordem de `List(Trecho)`, ou `0` se não houver. |
| `Processes.Exists(Pid As Long) As Boolean` | Diz se o PID está no snapshot atual, inclusive se não houver permissão para consultar seus detalhes. `0` retorna `False`. |
| `Processes.Name(Pid As Long) As String` | Nome do executável, com extensão. |
| `Processes.Path(Pid As Long) As String` | Caminho absoluto do executável, quando o Windows permite consultá-lo. |
| `Processes.ParentPid(Pid As Long) As Long` | PID do processo criador, conforme o snapshot. Esse PID pode já ter terminado. |
| `Processes.ParentName(Pid As Long) As String` | Nome do executável do pai original quando ainda identificável. |
| `Processes.ParentPath(Pid As Long) As String` | Caminho do executável do pai original quando ainda identificável. |
| `Processes.Threads(Pid As Long) As Long` | Número de threads no snapshot. |
| `Processes.User(Pid As Long) As String` | Conta do processo ou SID sem nome associado. |
| `Processes.CommandLine(Pid As Long) As String` | Linha de comando do processo, sujeita à permissão do Windows. |
| `Processes.CreatedAt(Pid As Long) As Date` | Data/hora UTC da criação. Útil em diagnósticos quando o mesmo PID pode reaparecer. |
| `Processes.Memory(Pid As Long [, Tipo As Long = MemoryKind.Working]) As ULong` | Memória em bytes conforme `MemoryKind`. Omitir `Tipo` retorna `WorkingSetSize`. |
| `Processes.CpuTimeMs(Pid As Long) As Double` | Tempo acumulado de CPU em ms (usuário + kernel). Para obter utilização, medir a diferença entre duas amostras. |
| `Processes.SessionId(Pid As Long) As Long` | Identificador da sessão Windows. |

### Tipos de memória

| `MemoryKind` | Medida em bytes |
|---|---|
| `Working` (padrão) | RAM residente total (`WorkingSetSize`). |
| `Private` | RAM residente privada (`PrivateWorkingSetSize`). |
| `Shared` | Parte compartilhável da RAM residente (`WorkingSetSize - PrivateWorkingSetSize`, na mesma captura). |
| `Commit` | Memória privada comprometida (`PrivateUsage`), esteja ou não residente. |

`Private` e `Shared` dependem do contador privado residente de `PROCESS_MEMORY_COUNTERS_EX2`. Se o Windows não fornecer esse contador, a consulta gera erro `57`; zero é um valor válido. Um `Tipo` inválido gera erro `5`.

## Afinidade

| Membro | Contrato |
|---|---|
| `Processes.SystemAffinity() As ULong` | Máscara das CPUs lógicas ativas do sistema, sem precisar de um PID. |
| `Process.Affinity As ULong` | Lê ou altera a máscara do alvo vinculado, usando o handle retido pela instância. Ao gravar, a máscara deve ser diferente de zero e usar apenas bits disponíveis. |
| `System.ProcessId As Long` | PID do processo que hospeda o ScriptPIE. |
| `System.Affinity As ULong` | Afinidade de CPU do processo que hospeda o ScriptPIE. |

O bit 0 representa a CPU lógica 0 do grupo. A primeira versão da API de afinidade cobre sistemas com um único grupo de processadores; em sistemas com vários grupos, a consulta deve indicar indisponibilidade, sem apresentar uma máscara parcial como se fosse global. Operações de escrita respeitam as permissões e restrições do Windows para o alvo.

## Término

| Método proposto | Contrato |
|---|---|
| `Processes.Kill(Pid As Long [, Codigo As Long = 1]) As Boolean` | Solicita término forçado apenas do PID indicado, sem esperar. `True` indica que o Windows aceitou a solicitação; `False`, que o processo já não estava ativo. O código deve caber em DWORD sem sinal. |

`Kill` é assíncrono.

## Integração com o acompanhamento existente

- `Process.Start`, `Open`, `Running`, `ExitCode` e `Close` já operam por instância. `Close` libera o acompanhamento sem encerrar o processo.
- Em uma expansão, preferir consultas e ações que usem o handle retido quando a identidade do processo precisar ser preservada entre chamadas.
- Um PID que desaparece informa erro `52` nas consultas de dados. Recusa de acesso do Windows gera erro `57`, sem confundir falta de permissão com ausência. Máscaras e códigos inválidos geram erro `5`.

## Verificação prevista

1. Enumerar um executável auxiliar iniciado fora do ScriptPIE, filtrar por nome e ler PID pai, caminho, threads e métricas.
2. Alterar a afinidade desse auxiliar para uma CPU disponível, confirmar a máscara e restaurar. Verificar rejeição de máscara zero ou CPU indisponível.
3. Solicitar o término do auxiliar, confirmar a transição sem bloquear o Loop e verificar `Kill` quando o PID já não estiver ativo.
4. Validar casos de processo que desaparece durante leitura, de acesso recusado e a compatibilidade da API de acompanhamento anterior. Integrar autocomplete, formatação e exemplo `.spie`.
