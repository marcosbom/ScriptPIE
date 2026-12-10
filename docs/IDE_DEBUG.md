# IDE, atalhos e depuração — entregas 7A/7B

O refinamento de layout, listas, busca e persistência do FPS está documentado em [IDE_LAYOUT.md](IDE_LAYOUT.md).

A assistência está em [IDE_PRODUCTIVITY.md](IDE_PRODUCTIVITY.md). A revisão dos controles está em [EXECUTION_KEYS.md](EXECUTION_KEYS.md): F5 executa/pausa/continua, F8 é Passo separado e F12 para; os três comandos locais agem no release. F8 não pausa durante execução. Valores nas tooltips/ajuda são exclusivos da pausa.

Shift+F8 passa por cima e Ctrl+F8 termina a rotina atual, com retorno ao próximo ponto executável do chamador. Ambos agem ao soltar F8, somente pausado, respeitando breakpoints. Contrato e exemplo: [DEBUG_DEPTH_STEPS.md](DEBUG_DEPTH_STEPS.md).

Atalhos definidos pelo autor: Shift+F2 para declaração, Ctrl+T para formatação com indentação, Ctrl+F/F3 para busca, F5 Play, F12 Stop, F8 passo e F9 breakpoint. A opção de avançar um ciclo respeita breakpoints. Durante pausa, as saídas do último ciclo publicado permanecem mantidas; F12 as libera.

## Atalhos

| Ação | Comando |
| --- | --- |
| Executar / pausar / continuar | F5 ao soltar ou botão dinâmico |
| Parar e liberar saídas | F12 ao soltar ou Parar (F12) |
| Parada global | Ctrl+Alt+F12 |
| Iniciar depuração / passo para dentro quando pausado | F8 ao soltar ou Passo (F8) |
| Passar por cima da chamada quando pausado | Shift+F8 ao soltar |
| Terminar a rotina e retornar ao chamador quando pausado | Ctrl+F8 ao soltar |
| Avançar até o próximo ciclo | Botão 1 ciclo no rodapé do editor |
| Alternar breakpoint | F9 ou clique na margem de números |
| Ir à declaração | Shift+F2 |
| Buscar | Ctrl+F |
| Buscar próximo | F3 ou Enter na barra de busca |
| Buscar anterior | Shift+F3 |
| Formatar e indentar a aba | Ctrl+T |
| Normalizar grafia/espaçamento preservando indentação | Ctrl+Shift+F |

F12 não é usado para navegação. A parada global Ctrl+Alt+F12 permanece um comando distinto.

## Primeiro F8 e passo a passo

Quando parado, F8 pausa **antes da primeira instrução executável**, na Inicialização ou no ciclo 0. A partir de uma pausa na Inicialização, o botão 1 ciclo vai até o início do ciclo 0, respeitando breakpoints.

Enquanto pausado, cada F8 permite avançar até a próxima parada executável. Rotinas BASIC são percorridas por dentro: para-se na primeira instrução do corpo, sem parar no cabeçalho da Sub/Function. Ao retornar, o passo continua no chamador. Native/intrínsecas/DLLs são uma única chamada externa; o depurador volta ao código BASIC quando a chamada retorna.

Declarações com inicializador são pontos de parada. A declaração é um passo único: o depurador não entra em chamadas feitas para inicializá-la. Declarações sem inicializador, Const, Type, Declare, cabeçalhos e rótulos não são paradas.

A unidade de passo é a instrução executável. Em linhas com `:`, pode haver várias paradas na mesma linha, diferenciadas pela coluna. If/While/Do/Select, Case avaliado, Next/Wend/Loop e saltos executáveis são pontos de controle; testes/saltos artificiais do lowering não criam passos extras. Next/Wend/Loop usam a linha física correta de fechamento, preservando as posições originais dos diagnósticos de execução.

Programas contendo somente declarações podem pausar na fronteira entre ciclos, sem selecionar uma declaração como se fosse executável.

## Avançar ciclo e continuar

O botão **1 ciclo** termina o que falta do ciclo atual e pausa antes da primeira instrução executável do próximo. Um breakpoint no caminho pode interromper antes. A primeira linha ainda não foi executada quando aparece selecionada.

F5 continua a partir do ponto atual, respeitando breakpoints. Não reinicia variáveis/estado ao sair de uma pausa. F12 encerra o Runtime e libera as saídas; a execução seguinte começa com um Runtime novo.

A linha amarela e a seta na margem indicam a próxima instrução. O cursor pode ser usado para busca ou navegação enquanto pausado; F8 segue o ponto de execução, não a posição do cursor.

## Breakpoints

F9 alterna um breakpoint na linha do cursor; clicar na margem tem o mesmo efeito. A marca é um círculo vermelho. Linhas conhecidas como declaração/sem código executável não recebem paradas. Quando o texto ainda está incompleto, a classificação é tolerante; somente posições executáveis resolvidas pelo programa compilado interrompem a execução.

Uma marca de linha corresponde à primeira coluna executável daquela linha, evitando nova interrupção em cada instrução separada por `:` na mesma passagem. Laços e chamadas podem atingir o breakpoint novamente em visitas posteriores. Continuar passa pelo ponto já interrompido, sem uma nova pausa imediata antes de executar a instrução atual.

As marcas acompanham os blocos do QTextDocument em edições anteriores à linha. Ctrl+T preserva as marcas, pois altera os textos das linhas sem substituir o documento inteiro. Breakpoints podem ser alternados durante execução/pausa; os textos ficam somente leitura durante a execução.

Os projetos .spie persistem a lista opcional de breakpoints por documento/linha. Projetos antigos sem esse campo continuam válidos. A lista vazia é omitida no salvamento.

## Saídas, entradas e tempo durante pausa

O contrato de publicação por ciclo é mantido. Enquanto pausado, as saídas **do último ciclo concluído** permanecem publicadas. Atribuições do ciclo em depuração ficam pendentes até ele terminar; um erro fatal/não tratado ou F12 libera as saídas conforme as regras existentes.

O snapshot primário de entradas e relógios permanece congelado. Teclado/mouse/SDL continuam sendo coletados no estado vivo, mas não há nova captura até começar outro ciclo. Assim, uma entrada recebida enquanto o ciclo está pausado aparece numa captura posterior, não altera retroativamente o ciclo atual.

System.Elapsed/Interval/DeltaTimer mantêm sua definição monotônica real: ao chegar ao próximo ciclo, o intervalo inclui o tempo de parede da pausa. Every e filtros usam o snapshot daquele ciclo; não são reavaliados pela interface de inspeção.

O tempo parado e a preparação da inspeção do depurador são excluídos do prazo cooperativo de 15 ms. O contador de instruções e o trabalho interpretado continuam sujeitos ao orçamento/cancelamento. A exclusão de tempo das DLLs permanece vigente. Parar não aborta uma DLL em andamento; cancela a espera do depurador imediatamente ou aguarda a chamada nativa retornar.

A pausa mínima real de 1 ms continua depois de todo o trabalho de cada ciclo concluído, inclusive publicação/monitor, também ao avançar por linha/ciclo. Não há catch-up para compensar o tempo parado.

## Inspeção e navegação

O monitor pausado contém valores parciais atuais, parâmetros, locais, constantes e arrays da rotina ativa, com sombreamento dos nomes globais. Ao retornar ao chamador, a inspeção muda de escopo. Campos de Type e arrays seguem os snapshots independentes da IDE. O Watch não executa rotinas ou DLLs.

Shift+F2 resolve variáveis/constantes/rotinas, parâmetros locais, rótulos e campos de tipos aninhados, inclusive a partir de elementos de arrays, entre as abas do projeto e os `.spi` ativos. A navegação usa índices tolerantes de declarações e não executa o script; quando necessário, abre o include em uma aba somente leitura.

## Busca e formatação

Ctrl+F abre a barra de busca na aba atual, usando a seleção como texto inicial quando aplicável. F3 avança e retorna ao início após a última ocorrência; Shift+F3 faz o percurso inverso. Aa ativa diferenciação de maiúsculas/minúsculas. Escape ou X fecha a barra.

Ctrl+T normaliza grafia/espaçamento e aplica quatro espaços por nível estrutural. Trata rotinas/Type, If/Else, For, While, Do/Loop e Select/Case, respeitando If curto, blocos completos na mesma linha e continuação de Declare. Literais e conteúdo de comentários são preservados; linhas internas de comentário em bloco não são reindentadas. A operação é idempotente e pode ser desfeita em um único Undo.

A formatação automática ao sair da linha continua preservando a indentação manual. Durante execução/pausa, a formatação respeita o modo somente leitura.

## Exemplo e verificação

examples/Depuracao.spie demonstra variáveis persistentes, chamada de rotina e locais, sem saídas físicas. Use F8 para iniciar, F9 numa instrução para marcar, F5 para continuar e F12 para parar.

As suítes de Core/Engine conferem exclusão das declarações, pontos reais de laço/case, entrada/retorno de rotinas, escopo local, bootstrap/ciclo, publicação atômica, entradas congeladas, orçamento da pausa e cancelamento. O smoke da IDE dispara os atalhos, verifica a linha selecionada/variáveis locais, navegação, busca, indentação e persistência de breakpoints.

Resultado: 42 verificações de debugger Core, 23 de Engine/debugger, 291 de editor/formatação e as 20 suítes completas aprovadas. O Core isolado também compilou/passou sem Qt/IDE. A verificação pela tela confirmou F8 físico, entrada na rotina com locais visíveis, F12 e breakpoint pela margem.

Observação da validação na DELL: o F9 global da webcam do LegacyBridge intercepta a tecla antes da IDE nesse ambiente. A ação F9 da IDE foi validada pelo smoke e a margem funciona normalmente; a configuração externa do LegacyBridge não foi alterada nesta entrega.
