# Decisões da primeira implementação

## Split com instância padrão e As New

O autor definiu Text como entrada, Delimiter padrão espaço (podendo ser uma String de várias unidades), Compare padrão vbBinaryCompare e separador vazio como um único token para texto não vazio. Token(N) é acesso direto base 1 e não altera a enumeração/resultados. O objeto padrão Split convive com objetos declarados As New Split, permitindo fontes e processamento aninhado independentes. Referências são valores de objeto gerenciados, distintos de Type packed e buffers de DLL. Contrato: SPLIT_API.md.


## Regex com dialeto único Voodoo

O autor escolheu manter seu dialeto híbrido Voodoo, sem Mode. Regex é um objeto por execução: Text/IgnoreCase graváveis, Matches para texto completo, Search sequencial, Reset e Index/Length/Value/Success. Estado permanece entre ciclos; Matches não consome o cursor de Search. Busca e padrões usam comprimentos explícitos ANSI/UTF-16 e NUL interno, com orçamento/cancelamento cooperativos. A sintaxe preserva curingas, classes, âncoras, alternativas e repetições possessivas, incluindo sinal opcional em #. A adaptação desktop elimina o teto Arduino de 100 repetições. Não foi exposto motor Fast/tokens separado. Contrato: REGEX_API.md.


## Índice direto de String e remoção do ponto

O autor escolheu eliminar o acesso com ponto após String e pediu ler caracteres diretamente com X(I), inclusive no laço que procura Chr(0). A leitura é base 1 e retorna uma String de uma unidade ANSI/UTF-16. O terminador externo não participa dos índices; o tamanho do cabeçalho é preservado. Len/LenB substituem Length/ByteLength. Metadados de arrays não são propriedades de String. Watch e ajuda seguem a mesma direção, com inspeção sem executar código. Contrato e exemplo em STRING_STORAGE.md e String_Indice.spie.


## String BASIC e armazenamento ANSI/Unicode — revisão do autor

O autor esclareceu que a dúvida adiada era a sintaxe global BASIC versus métodos com ponto. Escolheu funções BASIC; a classe/métodos Voodoo foi descartada como direção da API.

O autor determinou somente dois padrões: ANSI de 8 bits por unidade e Unicode de 16 bits UTF-16. O armazenamento possui DWORD de tamanho em bytes imediatamente antes dos dados, no formato de cabeçalho BSTR, e terminador 00/0000 fora do tamanho. Um novo NUL escrito pela DLL não muda o cabeçalho; o script/usuário trata o retorno. Unicode é o padrão adotado. Fonte, interface e .spie continuam UTF-8.

Declare com String exige padrão compatível em compilação. ByRef variável usa o endereço original; referências repetidas preservam identidade, substituindo a antiga regra de um buffer por parâmetro/última cópia vence. ByVal e temporários conservam semântica independente. A opção antiga UTF8/CP1252/ASCII foi substituída; arquivos pessoais não são reescritos automaticamente. Contrato atual: STRING_STORAGE.md. Registros mais antigos abaixo são históricos e subordinados a esta revisão.


## Transferência HID Feature

O autor pediu concluir GetHIDFeature e SetHIDFeature sobre a sessão existente. Ambas usam arrays Byte, offset físico desde LBound e o tamanho Feature do descritor incluindo Report ID. Get recebe o ID no primeiro byte do destino e só publica o candidato após sucesso; Set envia uma cópia completa sem alterar a origem. Retornam o tamanho inteiro após confirmação do driver, sem fila/zero/transferência parcial. Acessos Read/ReadWrite para Get e Write/ReadWrite para Set; Metadata continua somente capacidades.

São operações síncronas independentes das filas Input/Output, com buffer nativo e exclusão mútua próprios. Tempo de driver fica fora do prazo BASIC; Stop aguarda o retorno como DLL. Falha de transporte é persistente na sessão e em HIDError, sem modificar Err.LastDllError; falha de validação não invalida a conexão. Nenhum protocolo de equipamento entra no produto. Contrato: HID_IO_API.md; exemplo que restaura o estado externo: HID_Feature.spie.

## Abertura HID e buffers de relatórios

O autor pediu receber o caminho, abrir a coleção, consultar os tamanhos e preparar buffers para Read/Write. OpenHID consulta os descritores e dimensiona buffers/filas nativas, sem exigir tamanhos do script. O script fornece arrays Byte com capacidade para o relatório; limites dinâmicos/ReDim não fazem parte desta entrega.

ReadHID consome um relatório inteiro e retorna seu comprimento efetivo, ou zero sem esperar; WriteHID enfileira um relatório do tamanho Output e retorna esse tamanho ou zero, sem envio parcial. Arrays maiores e offset físico desde LBound são aceitos. O byte inicial é o Report ID Windows, inclusive zero; não se interpreta nem converte payload.

Acesso explícito Read/Write/ReadWrite/Metadata e fila de 1..4096 relatórios (64 padrão, até 4 MiB por direção ativa). RX excedida gera falha explícita; não há descarte/reconexão/reenvio automáticos. Stop/erro final cancela I/O e fecha as conexões. Serial e HID compartilham alocador lógico de handles para evitar colisões. FeatureReportLength é consultável; GetHIDFeature/SetHIDFeature completam a transferência de controle conforme a decisão abaixo. Contrato: HID_IO_API.md.

## Literais C/C++ com agrupamento visual escolhido pelo autor

O autor escolheu 0x para hexadecimal e 0b para binário. Pediu preenchimento automático com zeros até grupos de 2/4/8/16 dígitos hexadecimais e 8/16/32/64 binários. O grupo depende da quantidade de dígitos já escrita; zeros existentes não são removidos. A IDE normaliza ao usar os mecanismos habituais de formatação, sem interromper a digitação de um prefixo parcial.

Os literais continuam Long64, sem inferência de tipo pela largura visual. Até 64 bits são interpretados como padrão com sinal: 0xFFFFFFFF é 4294967295 e 0xFFFFFFFFFFFFFFFF é -1. Excesso de dígitos é erro 6, mesmo com zeros excedentes; caracteres inválidos/prefixo vazio são erro 5. Const, Optional, limites de arrays e expressões usam o mesmo lexer. O mínimo decimal existente e as regras de conversão permanecem.

Parser, formatação e ajuda compartilham uma análise independente de Qt/Windows. Os zeros são inseridos após o prefixo, preservando a correspondência do cursor e os ranges de campos/mirrors de snippets. Contrato: INTEGER_LITERALS.md.

## Enumeração HID com filtros VID/PID

O autor pediu enumeração filtrável por VID e PID para obter somente as coleções desejadas. ListHID usa dois filtros opcionais independentes, VID primeiro e PID segundo; -1 significa qualquer valor, preservando zero como ID real. Os filtros inteiros são de 0 a 65535 e podem ser omitidos separadamente.

A enumeração publica uma lista estável por execução, com índices base 1, ordenada por caminho de coleção. HIDPath/Name/Manufacturer/SerialNumber/VID/PID/UsagePage/Usage consultam a última lista; várias coleções de um mesmo USB permanecem distintas. Falha mantém a lista anterior, enquanto resultado vazio válido a substitui.

O serviço Windows usa SetupAPI e handles temporários de metadados, sem sessão de I/O ou consumo de relatórios. O Core recebe o serviço por injeção e mantém independência de Windows/Qt. IDs/usages indisponíveis retornam -1, textos opcionais vazios, e Strings seguem a codificação estrita do script. Abertura e transferência de relatórios continuam como etapa própria sobre o caminho obtido. Contrato: HID_API.md.

## Testes físicos e slots de controle na reconexão

O autor liberou a bancada para continuar os testes de serial, HID e controles após substituir cabo e conexão via hub. Os firmwares e protocolos ficaram em C:\_Arduino, externos ao produto. O teste binário passou pelos intrínsecos BASIC; Raw HID foi verificado externamente por Win32; quatro coleções de controle exercitaram o backend/Runtime real.

O ensaio encontrou troca de Joystick1..4 para Joystick5..8 após reset USB. WindowsBackend agora reutiliza o registro desconectado com o mesmo caminho de coleção SDL/Windows. Não usa o SDL instance ID transitório como identidade persistente e não une dispositivos apenas pelo nome ou VID/PID. A associação vale durante a vida do backend, sem novo arquivo de preferências; caminho ausente ou alterado não é presumido equivalente. Reconexão faz baseline de botões sem criar bordas fictícias.

Foram aprovadas 449 verificações físicas de controles e 31 suítes normais após a correção. Contrato/evidências: HARDWARE_TESTS.md.

## Comunicação serial genérica e bancada externa

O autor priorizou dispositivos Windows e comunicação/hardware, começando por funções genéricas como OpenSerial e enumeração para portas COM/RS232 comuns. Arduino, display e SuperIO.h são exclusivamente equipamentos/referências de teste; não fazem parte do software nem definem a API. O autor autorizou regravar o firmware da bancada. O protocolo de emulação de hardware fica para o futuro, sem CDC e com gravação por gravador.

O contrato inicial usa identificadores lógicos por execução, configuração explícita na abertura, Byte para leitura binária e Byte/String para escrita. ReadSerial/WriteSerial não esperam o equipamento: worker Windows overlapped e filas limitadas mantêm o loop ativo. Escrita pode aceitar somente um prefixo; cabe ao script avançar o offset. Enumeração mantém lista estável até atualizar. Linhas DTR/RTS são explícitas; não há reset/reconexão/reenvio/protocolo automático.

Parar/erro final fecha as portas antes da sinalização de término. Pausar mantém a comunicação em segundo plano. Efeitos de comunicação não participam do rollback de saídas Keyboard/Mouse; Err.LastDllError permanece reservado à API de DLL. Erros serial recuperáveis 52 (handle) e 57 (I/O) complementam o catálogo. Contrato: SERIAL_API.md; exemplos: Serial_Portas.spie e Serial_Terminal.spie.

## HeapSort/ShellSort numéricos nativos

O autor escolheu implementação C++ por tipo de array, com inicio/final opcionais validados entre LBound/UBound. Foram mantidos somente Byte, Short, Integer, Long, Float e Double, crescentes e no próprio armazenamento. Limites inclusivos omitidos usam as bordas do array; inválidos são rejeitados antes de o ordenador alterar os dados.

O autor determinou execução como DLL: sem consultas de parada/relógio/orçamento nos algoritmos e com exclusão do tempo nativo do prazo BASIC. Parar aguarda a chamada retornar. Templates acessam os vetores tipados originais; views de campos packed usam acesso escalar por memcpy, sem cópia/marshaling do array. Contrato: SORTING_API.md; exemplo: Ordenacao.spie.

## Passo por cima e saída de rotina

O autor definiu Shift+F8 para executar uma chamada sem entrar nela e Ctrl+F8 para terminar a rotina e parar na próxima instrução executável do chamador. Os dois comandos são exclusivos da pausa e seguem o disparo no release, sem autorrepetição. O acorde é reconhecido no press e conservado até o release de F8, sem cair em passo simples caso o modificador seja solto primeiro.

A implementação compara a profundidade real dos frames, inclusive em recursão. Breakpoints existentes têm prioridade, erros seguem a continuação real, e declarações/cabeçalhos não ganham paradas artificiais. Ctrl+F8 no Loop Principal é uma operação sem efeito. Contrato: DEBUG_DEPTH_STEPS.md; exemplo: Depuracao_Passos.spie. O autor limitou esta rodada a esses dois avanços.

## Fechamento dos itens 3/4/5 da IDE

O autor pediu diagnósticos multibyte, consolidação de projetos/configurações e desempenho nesta rodada, reservando a depuração avançada (item 6) para a próxima. A extensão .spie e o formato JSON UTF-8 versão 1 foram mantidos como definitivos, com validação atômica antes de aplicar, compatibilidade de FPS e preservação de metadados adicionais. Configurações de janela permanecem separadas.

A IDE converte a coluna UTF-8 do Core para posição UTF-16 e coluna humana por grafemas/tab stops, sem alterar Err.Column. Desempenho mede custos de captura, script/DLL, publicação e monitor, com média/máximo/P95 e folga de alvo. Pausa/inspeção não entra no custo de trabalho nem derruba o FPS ativo; o relógio real do script e o descanso de 1 ms permanecem preservados. Contratos: PROJECT_FORMAT.md e DIAGNOSTICS_PERFORMANCE.md.

## Janela persistente e snippets com campos

O autor priorizou persistir posição/tamanho/estado da janela e, em seguida, snippets produtivos. A geometria é uma configuração portátil da IDE em data/window.json, independente do projeto; minimização não altera a preferência normal/maximizada. Testes usam arquivo derivado da sessão isolada. Gravação atômica/debounced e ajuste à área disponível permitem reabrir a janela após mudança de monitor.

Os snippets atuais usam campos editáveis com Tab/Shift+Tab, Esc para encerrar mantendo o código e ocorrências ligadas dentro do bloco. O autocompletar tem prioridade quando há item selecionado; seu Tab confirma sem avançar o campo. Marcadores internos não entram no BASIC nem no .spie. Undo, carregamento de projeto, navegação fora dos campos e modo somente leitura encerram a sessão. Contrato: WINDOW_AND_SNIPPETS.md.

## Revisão dos controles após 7C — F5 dinâmico, F8 separado e F12 Stop

O autor corrigiu a combinação de Pausa/Passo: Pausa pertence ao F5 durante execução, no mesmo botão dinâmico de Executar/Continuar. Passo fica separado em F8 e não pausa um script em execução. Parar passa de F6 para F12. Os comandos locais F5/F8/F12 agem no release real, ignorando autorrepetição; perda de ativação ou transição de estado durante a tecla mantida cancela o disparo pendente. Esta revisão substitui as regras de botão/atalhos dos registros 7A/7C abaixo. Contrato: EXECUTION_KEYS.md.

Ctrl+Alt+F12 permanece a hotkey global independente. Publicação de saídas, snapshots, orçamento do depurador e chamadas DLL síncronas mantêm seus contratos.

## Entrega 7C — produtividade definida pelo autor

O autor escolheu sugestões após ponto, após As para tipos e após = para predefinidos compatíveis. Cima/Baixo selecionam; Enter confirma e quebra linha, Espaço confirma e insere espaço, Tab confirma somente o nome. Não inserir/fechar parênteses. A lista inicia sem item selecionado para preservar separadores normais até haver escolha.

Assinaturas aparecem por tooltip após 1 s de mouse parado na palavra; clique atualiza Ajuda Contextual com a documentação. Valores somente durante pausa, com escopo ativo e sem executar código/DLL. Pausa/Passo (F8) foi movido para entre Executar e Parar; executando, pausa na próxima instrução; pausado, avança; parado, mantém o primeiro ciclo completo antes da pausa. Contrato: IDE_PRODUCTIVITY.md.

## Entrega 7B — refinamento visual e seleção de FPS

O autor pediu o rótulo Máximo, a opção 90 FPS, listas de FPS/Rotinas imediatamente sob o campo sem faixas brancas, X legível na busca e painel inferior menor restrito à coluna do código. Log, Erros e Debug possuem páginas próprias; a lista de erros não é duplicada no Log. As colunas laterais se estendem até a base, ampliando a Ajuda Contextual.

A seleção é identificada pelo valor do item (30/60/90/120/0), não pelo índice visual. O .spie persiste fps e layoutVersion=2, conservando fpsIndex compatível com o formato anterior. Projetos antigos com índices 0/1/2/3 continuam significando 30/60/120/Máximo. Para 90 FPS, leitores anteriores recebem o fallback de 60. A migração visual ocorre em memória; textos e Watch são preservados.

Máximo significa System.FPS=0, com o descanso mínimo real de 1 ms após todo o trabalho de cada ciclo. O contrato temporal e a precedência de System.FPS no script permanecem os mesmos. Detalhes e validação: IDE_LAYOUT.md.

## Entrega 7A — atalhos e depuração definidos pelo autor

O autor corrigiu navegação para Shift+F2 (não F12), pediu Ctrl+T para autoformatação/indentação, Ctrl+F/F3 para busca, F5 Play, F6 Stop, F8 para passo e F9 para breakpoint. Também pediu avanço por ciclo, sempre buscando o início do próximo ciclo. Confirmou que esse avanço respeita breakpoints e que a pausa mantém as saídas do último ciclo publicado; F6 libera tudo.

F8 ao iniciar executa um ciclo completo e pausa antes da primeira instrução executável do segundo, salvo breakpoint no caminho. Depois entra nas rotinas BASIC instrução a instrução, pulando declarações, cabeçalhos, rótulos e inicializadores declarativos. DLL/intrínsecas são chamadas únicas. Loop/Next/Wend e Case usam pontos de fonte executáveis; instruções artificiais do lowering não criam passos extras.

Pausa/inspeção são descontadas do prazo cooperativo. Snapshot de entradas/tempo permanece congelado; o intervalo real seguinte inclui a pausa. Publicação continua atômica por ciclo e a espera real de 1 ms ocorre após todo o trabalho. A inspeção pausada inclui parâmetros/locais/arrays da rotina ativa, com sombreamento. F5 continua o Runtime e F6 cancela a espera do depurador; DLL em andamento continua com a política síncrona aprovada em 6E.

Editor mostra linha/seta amarela e marcas vermelhas. Breakpoints acompanham blocos do documento, podem mudar durante execução e são opcionais no projeto .spie. Busca funciona na aba atual e retorna ao começo; Shift+F3 faz o inverso. Ctrl+T normaliza e indenta com quatro espaços, preserva literais/comentários/marcas e gera um Undo. Shift+F2 e a lista Rotinas… usam índices de declarações tolerantes, sem executar código. Contrato: IDE_DEBUG.md; exemplo: Depuracao.spie.

## Entrega 6E — Declare e regras de DLL confirmadas pelo autor

O autor escolheu declarações no estilo VB6 na aba Funções e Procedimentos. ANSI do Windows/ACP é o padrão (Ansi opcional); Unicode seleciona UTF-16 para buffers String e processamento do retorno. ByRef é padrão; no caso String, representa char*/wchar_t* com cópia de volta do conteúdo, sem indireção char**. A capacidade segue a String previamente preparada, mais NUL; Unicode usa dois bytes por unidade UTF-16.

Cada parâmetro String tem seu próprio buffer, mesmo quando a variável é repetida. Esta regra substitui a sugestão anterior de compartilhar buffers: o autor determinou que a última cópia de volta processada vence. ByVal String usa temporário sem alterar o chamador. Retorno As String é ponteiro copiado imediatamente antes de seguir o script; não é liberado automaticamente. Ponteiro nulo produz String vazia. Conversores AnsiPtrToString/UnicodePtrToString permitem retorno Long explícito.

Any é permitido apenas ByRef em Declare e para armazenamento de largura fixa. ByVal Any é proibido. Não foram criados tipos grandes sem sinal: DWORD usa Integer, ponteiros usam Long, preservando bits negativos. Err.LastDllError captura GetLastError antes de qualquer conversão e armazena os bits assinados de DWORD; persiste entre ciclos e Err.Clear.

DLLs ficam fora do orçamento temporal do interpretador. A fase de interoperabilidade nativa é descontada do prazo; o código BASIC continua limitado/cancelável. As chamadas são síncronas, sem timeout imposto ao corpo da DLL; Parar aguarda o retorno. A pausa real mínima de 1 ms ocorre após todo o trabalho do ciclo, inclusive DLL, publicação e monitor.

A implementação usa NativeServices injetado no Core e dyncall 1.4 estático no backend Windows x64. A ABI de registros/pilha é testada com DLL própria. Arrays numéricos/Type ByRef usam o buffer original; campos e escalares de largura fixa mantêm suas representações. Declarações são resolvidas sob demanda, com Lib/Alias exatos. Contrato completo: DECLARE_API.md; exemplo: Declare_DLL.spie.

## Entrega 6D — base binária e Type packed

O autor aprovou primeiro a separação Short=16, Integer=32 e Long=64 bits, com arrays contíguos, e priorizou essa base antes dos ordenadores/fusão. Confirmou explicitamente incluir Type utilizável no BASIC, sem padding por padrão, com campos numéricos, tipos aninhados e arrays fixos. Esta decisão substitui o alias Integer=Long da entrega 4.

Arrays numéricos usam vetores do tipo físico. Campos de Type usam layout fixo em bytes, com acesso escalar por memcpy para posições desalinhadas. ByRef mantém referências lógicas ao original; ByVal copia conforme a linguagem. Type admite campos fixos Byte/Short/Integer/Long/Float/Double/Boolean (Boolean 1 byte 0/1), Type aninhado e arrays fixos. String dinâmica não faz parte desse layout.

Pack 1 é o padrão e não insere padding interno/final. Pack 2/4/8 pode ser solicitado para acompanhar o contrato externo. SizeOf e OffsetOf expõem tamanho e posição; WriteBytes/ReadBytes serializam/deserializam explicitamente em little-endian (padrão) ou big-endian por campo/elemento. Decode valida candidato completo antes de alterar o destino.

A ponte nativa C++ empresta o buffer original e seu stride numa chamada síncrona. Uma DLL separada, com exports C e struct packed, verifica sizeof/offsets e escreve diretamente nos arrays/Type do interpretador. Não há cópia de retorno nesse caminho. O carregador genérico/Declare no BASIC é integração posterior; a base de memória e ABI está pronta para ele. Contrato completo: BINARY_LAYOUT.md; exemplo: TiposBinarios.spie.

Escalares/expressões continuam usando Value como transporte interno; isso não é o layout binário externo. Aritmética inteira promove a Long; bitwise usa a maior largura; shifts/Not conservam a largura. ByRef exige tipo exato. Exemplos/testes foram migrados, mas a sessão e os projetos do usuário não são reescritos automaticamente.

## Entrega 6C — suavização por ciclo e FPS definido no script

Após a entrega matemática, o autor definiu que a suavização deve usar coeficientes por amostra/ciclo, sem conversão temporal automática. A proposta anterior de Smooth por constante de tempo foi substituída por essa preferência. A resposta do filtro acompanha o FPS escolhido pelo script.

O autor autorizou implementar os filtros com histórico e tornar System.FPS gravável. `System.FPS = 100` no começo do Loop Principal usa período-alvo de 10 ms. São aceitas taxas inteiras 0..1000, com zero em modo máximo. O combo configura a taxa inicial de cada Run; a última atribuição válida do script configura a próxima espera e permanece até outra configuração. Leitura na mesma instrução/ciclo vê a configuração pendente. A publicação da taxa acompanha a transação das saídas, incluindo rollback de instrução/chamada e descarte de ciclo não tratado/fatal.

System.DeltaTimer fornece o intervalo real entre capturas/inícios de ciclo em milissegundos Double, congelado no snapshot, com zero no primeiro ciclo; não apenas 1000/FPS. System.Interval/Elapsed e APIs existentes mantêm suas unidades documentadas em segundos.

Os nove algoritmos de filtro fazem parte do objeto `Filter`. A API avulsa foi retirada conforme decisão do autor: as versões preliminares da linguagem não exigem compatibilidade; as melhorias definem a especificação final. O histórico pertence à instância, cada `Update` bem-sucedido insere uma amostra e `Reset()` reinicia o histórico. `Smooth` usa `saida = anterior + fator * (entrada - anterior)` por amostra; `RateLimit` usa passo por atualização. `Derivative` e `Integrate` recebem `DeltaMs` explícito. O erro ou cancelamento de `Update` preserva o último estado.

Limites: 16384 instâncias, 4096 amostras por janela, 65536 amostras simultâneas. `Median` coopera com orçamento e cancelamento durante a ordenação. A pausa mínima de 1 ms após todo o trabalho permanece vigente. Contrato e exemplos: [FILTERS_API.md](FILTERS_API.md) e `examples/Filtros.spie`.

## Entrega 6B — matemática e transformações sem histórico

Após examinar as referências Arduino e C:\_Arduino\Mayflash_Wii3, o autor limitou a primeira leva à base matemática e às transformações sem histórico. Confirmou Round com metades para longe de zero e o nome **Map**, com Optional para limitar. O padrão True segue a proposta discutida e o range limitado usado no Wii; False permite extrapolar.

Implementadas seis constantes Double somente leitura (PI, HALF_PI, TWO_PI, DEG_TO_RAD, RAD_TO_DEG, EULER) e 25 funções Double: Sin/Cos/Tan, Asin/Acos/Atan/Atan2, Sqrt/Pow/Sq, Exp/Log/Log10, Radians/Degrees, Floor/Ceil/Round/Trunc/Hypot e Map/Lerp/Wrap/WrapAngle/AngleDelta. Atan2 usa (y,x); ângulos usam radianos. Map admite faixas invertidas e divisão real. Wrap usa intervalo semiaberto; WrapAngle e AngleDelta usam [-PI,PI), com empate em -PI.

Domínio/argumento inválido é erro 5, resultado não finito/overflow é 6 e tipo incompatível é 13. Atan2(0,0) não tem direção e é rejeitado; Pow(0,0)=1. Underflow finito pode produzir zero. Funções não alteram argumentos, são avaliadas na ordem da chamada, não guardam histórico e preservam On Error/cancelamento/orçamento. Constantes podem compor Const/Optional; chamadas continuam fora dessas expressões constantes, conforme a regra anterior.

Editor, ajuda, Watch por variáveis do exemplo e diagnósticos integrados acompanham a implementação. Contrato: MATH_API.md; exemplo: Matematica.spie. Delta/Smooth/Derivative/Integrate, filtros circulares, identidade/reset de instâncias e fusão de sensores permanecem para a discussão seguinte.

## Escopo definido pelo autor

Primeira entrega para Windows: entradas físicas de teclado, mouse e controles conectados ao computador; saídas de teclado/mouse por software. Backends de hardware, Raw HID e Raspberry Pi serão tratados posteriormente.

A imagem `IDE ScriptPIE em execução.png`, na raiz do projeto, é a referência principal de layout e identidade visual. A tela da DELL está em 1440×900; painéis são redimensionáveis para preservar legibilidade e o espaço do editor.

## Semântica confirmada pelo autor

- Saídas de teclas/botões são reconstruídas a cada ciclo. Ausência de atribuição no ciclo seguinte significa soltar.
- A última atribuição ao mesmo destino no ciclo vence.
- Mouse.X e Mouse.Y são deslocamentos relativos por ciclo. Na leitura, representam o deslocamento físico acumulado no intervalo.

## Incremento e decremento

O autor solicitou a inclusão de incremento/decremento inspirados no C ou na forma Inc/Dec. A linguagem agora aceita `X++`, `X--`, `Inc X` e `Dec X` como instruções equivalentes para variáveis numéricas. As regras e os limites desta primeira implementação estão no README.

## Formatação de linhas

O autor solicitou normalização ao sair da linha, inspirada no VB6: palavras conhecidas com grafia canônica iniciada em maiúscula, identificadores com o case das declarações, indentação inicial livre, Tab de quatro espaços e espaçamento uniforme. A implementação preserva literais e comentários e trata sinais unários, operadores pós-fixados e pontuação consecutiva como exceções contextuais.

A formatação é aplicada ao deixar a linha ou o editor; Ctrl+Shift+F normaliza a aba inteira. As regras detalhadas estão no README. O formatador considera declarações e escopos das duas abas sem depender de suporte do runtime a todas as construções editadas.

## Sub e Function

O autor definiu suporte a Sub/Function, ByVal e ByRef com **ByRef implícito**, Optional com valor padrão obrigatório, atribuição ao nome da Function e Exit Function coexistindo com Return valor. A implementação inclui também Exit Sub, Return sem valor, Dim local, Static e recursão limitada.

As convenções de chamadas, conversão/cópia temporária, tipos explícitos e valores opcionais estão descritas no README. Falhas transportam a origem da aba junto à linha/coluna. O núcleo mantém valores, análise sintática e execução em módulos independentes, sem dependência de Windows ou Qt.

## Deslocamentos inteiros — convenção inicial, atualizada pela entrega 4

O autor solicitou os operadores `<<` e `>>` nos inteiros. A implementação inicial usava Byte de 8 bits sem sinal, Integer de 32 bits e Long de 64 bits com sinal. A entrega 4 unificou Integer/Long em 64 bits; as regras atuais estão no README e na seção da entrega 4 abaixo.

Na convenção inicial, `&` era AND inteiro, `+` concatenava duas strings e And/Or/Not eram apenas booleanos. Essas regras foram substituídas pela entrega 4 após definição explícita do autor.

## Option String Code

O autor propôs seleção explícita entre CP1252, UTF-8 e ASCII textual, permitindo correspondência 1:1 nos modos de um byte. A faixa inicialmente imprimível (32–126) foi ampliada a pedido do autor para incluir Tab (9), LF (10) e CR (13), preservados como bytes de mensagens. A diretiva global é `Option String Code ...`, no início de uma aba, e é compartilhada pelas duas abas. O padrão permanece UTF-8.

Conversões são estritas e sem substituição silenciosa. O runtime armazena os bytes selecionados; editor/projeto e apresentação permanecem Unicode/UTF-8. Length conta unidades de texto (code points em UTF-8; bytes/caracteres em CP1252 e ASCII); ByteLength conta armazenamento em bytes. As regras e os limites estão no README.

## Estruturas de controle

O autor autorizou a implementação do primeiro marco do roadmap: Select Case, todas as variantes de Do/Loop, Exit Do, Exit For e separador `:`. Select avalia o seletor uma vez, respeita o primeiro ramo correspondente e não possui fall-through. Case aceita alternativas, intervalos inclusivos e comparações Is; Case Else é o último ramo.

Saídas de laço são distintas de retornos de rotina: atravessam estruturas intermediárias até o laço correspondente mais próximo, sem cruzar chamadas. O incremento do For e o pós-teste do Do são omitidos ao sair explicitamente. Condições continuam estritamente Boolean e todos os caminhos respeitam o orçamento/cancelamento.

O separador preserva locais de origem e não altera literais/comentários. Em If curto, as instruções da mesma linha pertencem ao ramo até Else, fim da linha ou fechamento da estrutura externa. `Then :` abre um If em bloco. As regras completas e os exemplos estão no README. ElseIf, a grafia alternativa End If e Exit Select continuam propostas separadas.

## Constantes e arrays

O autor autorizou o segundo marco: Const e arrays unidimensionais tipados. Const é resolvida na compilação, aceita tipo explícito ou inferido e possui escopo global/de módulo ou local de rotina. Referências adiantadas são permitidas; ciclos são rejeitados. Não pode ser usada como destino de atribuição, incremento ou For. Argumento Const em parâmetro escalar ByRef usa temporário.

Arrays usam limites inclusivos constantes: `Dim a(0 To 15) As Long`; a forma `Dim a(15)` começa em zero. Limites negativos explícitos são válidos. Índices exigem valor inteiro e são verificados em todo acesso. LBound, UBound, Length, LowerBound e UpperBound consultam os limites/quantidade. Arrays globais persistem entre ciclos; Dim local é novo por chamada e Static persiste por rotina.

A regra de parâmetros acompanha a linguagem existente: `itens() As Tipo` é ByRef por padrão; ByVal copia elementos e limites. Esta implementação de ByVal array é uma convenção do ScriptPIE, sem presumir equivalência completa ao VB6. Tipos dos elementos devem coincidir, e parâmetros array são obrigatórios. Elementos individuais podem ser vinculados a parâmetros escalares ByRef. Não há redimensionamento nem retorno de arrays nesta etapa.

O armazenamento dos arrays é separado dos valores escalares e limitado a 16.384 elementos por array e 65.536 simultâneos por Runtime. Criação/cópia respeita cancelamento/orçamento; armazenamento local/cópias é liberado ao retornar ou falhar. Watch recebe snapshots independentes, incluindo conversão de strings apenas para apresentação. As regras completas e o exemplo estão no README.

## Entrega 3 — rótulos e tratamento de erros

O autor autorizou a entrega 3 antes da discussão sobre bits: rótulos, GoTo, On Error, Resume e Err. A AST validada agora também gera um plano linear com origem de cada instrução e regiões de controle, permitindo retomar instruções aninhadas sem perder limites/passos de For.

Rótulos são identificadores no início da linha física, com namespace por rotina separado de variáveis. Saltos comuns só permanecem na mesma região ou saem para ancestrais; entradas em ramos/laços sem cabeçalho e saltos entre rotinas são rejeitados. Destinos de On Error ficam no nível principal da rotina. Resume Rotulo valida sua região em relação à instrução suspensa.

Cada chamada possui seu próprio tratador. Erro no tratador ativo sobe ao chamador, mesmo depois de mudar On Error. Resume repete a instrução; Resume Next avança; erro propagado retoma na chamada inteira do chamador. Metadados de For são restaurados; variáveis/arrays/ByRef e logs não são revertidos. Err guarda código/descrição/linha/coluna/aba/rotina da origem. On Error e Resume limpam Err; Err.Clear não apaga a continuação. O Loop Principal reinicia tratador e Err por ciclo.

Saídas usam um diário de alterações por instrução: uma chamada que falha reverte suas próprias saídas, preservando instruções anteriores concluídas. Recuperação permite publicar o ciclo válido; falha não tratada/fatal continua descartando o ciclo inteiro. Cancelamento, orçamento, limite de chamadas/recursos e falhas internas graves não são capturáveis.

Os códigos estáveis e as regras detalhadas estão no README. O catálogo é inspirado parcialmente no VB6, sem presumir compatibilidade completa. Esta entrega não decide novas regras de operadores; a discussão sobre bits é o próximo assunto solicitado pelo autor.

## Entrega 4 — operadores e tipos

O autor autorizou implementar o bloco de operadores discutido após a entrega 3. As regras atuais substituem as convenções iniciais de Integer de 32 bits, & como AND inteiro e + como concatenação.

- Integer e Long são aliases do mesmo inteiro com sinal de 64 bits, inclusive em ByRef e arrays. Byte conserva sua faixa e semântica de 8 bits sem sinal.
- And/Or/Xor/Not atuam bit a bit em inteiros e logicamente em Boolean, sem mistura implícita de Boolean com inteiro. Uma comparação explícita como `(numero <> 0) And habilitado` é válida.
- And/Or booleanos conservam curto-circuito, por preferência expressa do autor.
- `&` é exclusivo para String com String. String + String, String & inteiro e String & Boolean são erros; `(String)valor` permite conversão textual explícita.
- Divisão entre inteiros produz inteiro, truncado em direção a zero. Mod inteiro preserva `a = (a / b) * b + (a Mod b)`, com resto de sinal igual ao dividendo quando não zero.
- `(Double)valor` implementa a sintaxe proposta pelo autor para pedir divisão real de valores inteiros. A promoção numérica anterior entre inteiros e reais foi conservada; / é inteiro somente quando ambos os valores são inteiros.
- Dois Byte conservam 8 bits em And/Or/Xor e Not; Byte misturado a Integer/Long promove para 64 bits. Aritmética e sinais unários de Byte promovem para 64 bits. << e >> conservam a largura do operando esquerdo.
- Casts numéricos conferem limites; casts reais para inteiros truncam em direção a zero, enquanto conversões implícitas continuam rejeitando frações. String para número e Boolean/número não são convertidos por cast nesta etapa. Float conserva sua precisão própria.
- Precedência segue a ordem documentada no README, com comparações antes de Not, depois And/Or/Xor. Tipos incompatíveis conhecidos são rejeitados na compilação; entradas externas sem tipo estático são verificadas em runtime. Erros mantêm o catálogo e o tratamento da entrega 3.

## Entrega 5A — funções globais BASIC de String

Após revisar o inventário da Voodoo, o autor restringiu a entrega atual às funções BASIC, adiando os métodos/propriedades da Voodoo. Foram implementadas Left, Right, Mid, Chr, Asc, Len, LenB, Trim/LTrim/RTrim, LCase/UCase, InStr/InStrRev, StrComp, Replace, Space, String e StrReverse, retornando valores novos sem alterar a origem.

Posições seguem base 1, com opcionais, buscas e retorno de sufixo de Replace conforme a família VB6/VBA. Os casos de borda foram conferidos na documentação Microsoft e no VBScript do Windows. Trim remove apenas espaço U+0020; não é a limpeza de whitespace da Voodoo. Numericidade e ausência de coerção Boolean/String seguem a tipagem forte do projeto.

O contrato de String Code permanece: ASCII/CP1252 têm um byte por caractere; UTF-8 usa code points completos, não unidades UTF-16/BSTR. Len acompanha Length e LenB acompanha ByteLength. Chr/Asc usam a tabela ANSI CP1252 e convertem estritamente para o código do projeto. Caracteres/controles proibidos em ASCII textual continuam gerando erro 1005.

Para caixa e comparação/busca textual, a IDE usa NLS/locale do usuário no backend Windows. O Core recebe callbacks TextServices, sem dependências Windows/Qt, e possui fallback ASCII/Latin-1/CP1252 para execução isolada. O custo nativo é acompanhado pelo orçamento/cancelamento cooperativo.

As constantes vbBinaryCompare/vbTextCompare/vbUseCompareOption e os controles vb... são somente leitura; constantes de texto são materializadas apenas quando referenciadas, de acordo com String Code. Const/Optional aceitam esses nomes, mas não chamadas de funções, conforme as regras existentes.

O README contém assinaturas, limites, adaptações de compatibilidade e o exemplo String_BASIC.spie. A questão de índices por bytes versus caracteres dos métodos Voodoo permanece para uma entrega futura e não bloqueia as funções globais BASIC.

## Entrega 6 — tempo e transições de entrada

O autor aprovou captura antes do script em um primário congelado, sincronização do secundário no primeiro ciclo e cópia ao secundário no fim do ciclo. O backend mantém estado vivo separado e acumula subidas/descidas entre capturas; a transferência de estado/contadores/timestamps e sua drenagem são atômicas. Consultas não consomem eventos e monitores comuns não drenam as bordas.

Pressed/Released, PressCount/ReleaseCount e HeldTime/HeldDown vinculam referências de propriedades de tecla/botão na compilação, preservando o tipo Boolean da leitura normal. Não há coerção Boolean/enum. Os snapshots conservam toques completos entre ciclos; repetição de tecla mantida e eventos sintéticos não criam novas bordas. Botões SDL usam eventos em fila e estado como complemento, com ressincronização de hotplug.

System.Elapsed/Interval/Cycle são monotônicos e congelados por ciclo, começando em 0/0/0. Durações são em segundos. Pressão já mantida ao iniciar conta desde a primeira captura, sem subida fictícia. HeldDown é contínuo após o limiar; soltura zera HeldTime.

Every tem histórico por ocorrência AST, primeira avaliação False, descarte de rajadas atrasadas e manutenção de fase. Repetidas avaliações no mesmo ciclo recebem o mesmo valor; o argumento é avaliado normalmente e mudanças de período são adotadas na primeira consulta de um novo ciclo. Nova execução recria os históricos.

O autor acrescentou o piso de 1 ms mesmo no ilimitado como proteção. Para também proteger ciclos pesados, foi explicitado e implementado 1 ms de pausa após TODO o trabalho do ciclo, além do tempo de execução. Nas taxas fixas espera-se max(início+período, fimDoTrabalho+1 ms); mudanças de taxa/despertares não furam o piso e parada interrompe a espera. O orçamento de 15 ms/50.000 avaliações continua fatal e independente dessa pausa.

Testes verificam snapshots/contadores, ciclos e Every com relógio injetado, pausa real com trabalho pesado/mudanças de FPS, cancelamento de espera e eventos SDL curtos/ressincronização. Os detalhes, limitações de fontes e o exemplo TempoBordas.spie estão no README. Delta/Smooth/filtros e MapRange ficam para um bloco separado a discutir.

## Interoperabilidade binária — adiada pelo autor

O autor decidiu tratar layouts binários quando forem abordadas as integrações GPIO/microcontroladores, RS232/serial e DLLs. Ficam para essa etapa: Type com armazenamento tipado real, tipos de largura fixa para campos externos, buffers compactos, padding/alinhamento, packing, endianness e ABI/assinaturas/convenções de chamada de DLLs.

A unificação Integer/Long de cálculo não define o layout de futuras estruturas externas. Hoje, os inteiros de Byte/Integer/Long ficam em int64_t dentro de Value e os arrays usam Value por elemento; isso não representa um buffer compacto de bytes. As regras futuras de interoperabilidade não devem ser inferidas da representação interna do interpretador.

## Escolhas técnicas desta implementação

- C++17, Qt 6.8.3 Widgets, MinGW 13.1.0 compatível com o kit e SDL 3.4.20.
- Core e contratos de dispositivo sem dependência de Windows ou Qt.
- Raw Input para teclado/mouse; SDL3 para joysticks; SendInput para saídas.
- Agendamento em thread própria, relógio monotônico e prazos entre inícios de ciclo.
- Backend Windows solicita resolução de timer de 1 ms durante a execução e a libera ao terminar.
- Interface atualizada separadamente do runtime; sem parsing por ciclo.
- Distribuição por pasta com DLLs e plugins locais.

## Convenções provisórias

O formato de projeto `.spie`, as conversões numéricas, os nomes/slots e a normalização dos controles estão documentados no README como convenções do protótipo. Não representam aprovação definitiva de todos os itens em aberto da especificação inicial.

A documentação inicial `scriptpie_spec.md` continua preservada como referência de visão e evolução da linguagem.

## 15/11/2026 — Regex instanciável e escrita indexada String

- Pedido do autor: As New Regex e Texto(I) = "a".
- Regex usa a mesma semântica de referências já entregue para Split: padrão pronto, As New independente, Dim/Static por escopo, ByVal compartilha objeto e ByRef pode rebind, retorno BASIC e snapshots por nome. Receptor retido antes dos argumentos; arrays/Type/DLL/Optional não aceitam objetos.
- Escrita String base 1 substitui exatamente uma unidade ANSI/UTF-16, incluindo NUL/surrogate isolado, mantendo comprimento/cabeçalho/terminador. Literal/constante não unitária: erro 5 na compilação. Valor dinâmico não unitário: erro 5 antes da escrita; tipo 13 e bounds 9. Índice e RHS avaliados uma vez em ordem; bounds revalidado se chamadas alterarem a variável. COW conserva cópias e snapshots, ByRef altera o original. Leitura indexada permanece valor independente.

## 15/11/2026 — Casts numéricos de String e Val

- Pedido do autor: casts para número completo e Val(Texto) capaz de procurar o primeiro número em texto, como R$ 5,66.
- O autor confirmou agrupamento de milhares tanto em R$ 1.234,56 quanto em $ 1,234.56. Separador único permanece decimal; grupos validados antes de remover pontuação. Val retorna Double; ausência de número retorna zero.
- Cast estrito aceita gramática decimal com ponto, sinal, expoente e espaços ASCII externos; texto não numérico usa erro 13 e overflow erro 6. Inteiros truncam para zero com processamento decimal exato, sem intermediário Double. Boolean e conversões implícitas não foram ampliados.
- ANSI/UTF-16 contados por cabeçalho, NUL incluído, cooperação com orçamento/Stop e nenhuma mutação da String. Contrato completo: NUMERIC_TEXT.md.

## 15/11/2026 — Date especial de Double e DateTime com ordem

- Pedido do autor: Date como Double especial, calendário inválido gera erro, conversão de String com um segundo argumento explícito indicando ordem.
- Date carrega identidade própria e oito bytes OLE/VB6, base 30/12/1899, anos 0100..9999. Comparações/aritmética são cronológicas inclusive para frações OLE negativas. Ano textual tem quatro dígitos; não há normalização de 31/02 ou componente fora da faixa.
- DateTime(Texto, ordem) exige vbDayFirst=0 (DMY), vbMonthFirst=1 (MDY) ou vbYearFirst=2 (YMD). Data / - . consistente e horário opcional HH:mm[:ss[.fff]], sem inferir locale/fuso ou aceitar lixo final.
- DateSerial/TimeSerial/Now e componentes acompanham a base. Now vem do relógio local por serviço injetável; Date não armazena fuso. Arrays, packed Type e Declare usam Double de oito bytes. Watch e cast String usam ISO enquanto Format ainda é a próxima etapa. Contrato: DATE_API.md.

## 16/11/2026 — Format e Any/VarType no BASIC

- O autor escolheu Any + VarType para externalizar o despacho de tipos ao script. Parâmetros escalares obrigatórios vinculam o tipo concreto por chamada, ByVal/ByRef, preservando larguras e Date. Não são variáveis Variant mutáveis de tipo. Declare Any continua ponteiro ByRef para armazenamento fixo.
- Format recebe Date/número e máscara; datas usam mm para mês e nn para minuto, hora 24h. Números usam 0/#, separadores definidos pela máscara, arredondamento decimal half-away, até 30 casas, percentagem, literais e seções positivo/negativo/zero. Long não passa por Double. Contrato: FORMAT_ANY.md.

## 16/11/2026 — Currency para cálculos decimais de centavos

- O autor confirmou quatro casas fixas. Currency é int64 com escala 10000, com faixa/overflow verificados e tipo concreto próprio, vbCurrency=6.
- + e - exatos; * e / com intermediário inteiro largo e arredondamento de metades para longe de zero. Operações com inteiros são permitidas; Float/Double exigem cast explícito para impedir promoção binária silenciosa.
- Cast textual puro preserva dígitos sem Double; inicialização numérica arredonda para quatro casas. Format/Any, arrays/Type/endian e ABI nativa CY/int64 integrados. O caso 1.00 - 0.90 produz 0.1000 e dez centavos exatos. Contrato: CURRENCY_API.md.

## 16/11/2026 — Arrays dinâmicos e For Each

- Pedido do autor: Dim valores() As Double, ReDim, ReDim Preserve e For Each valor As Double In valores.
- Um descritor compartilhado separa identidade e buffer: ByRef redimensiona no chamador, ByVal copia; Dim/Static seguem seus escopos atuais. Sem dimensões, Length=0/enumeração vazia e bounds/índices erro 9. Preserve exige o mesmo limite inferior e valida o candidato antes da troca.
- For Each unidimensional captura a fonte uma vez, copia cada elemento em ordem de índice e usa variável do mesmo tipo. As inline declara no escopo Dim atual; sem As reutiliza variável. Exit For, GoTo/Return/Resume e depuração integrados.
- Empréstimos de buffer protegem endereços e elementos referenciados: ReDim durante enumeração/ByRef de elemento/nativo gera erro 10. Limites atuais 16384 por array/65536 vivos preservados, com crédito para substituição atômica. Contrato: DYNAMIC_ARRAYS.md.
