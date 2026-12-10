# Produtividade da IDE — entrega 7C

Regras definidas pelo autor em 12/11/2026.

Evolução posterior: [janela persistente e campos nos snippets](WINDOW_AND_SNIPPETS.md). Em um campo, Tab navega; com sugestão selecionada, primeiro confirma o nome.

Exemplo sem saídas físicas: `examples/Produtividade_IDE.spie`.

## Sugestões contextuais

A lista abre ao digitar:

- `.`: propriedades de Keyboard/Mouse/JoystickN/System/Err/Debug, campos de Type e propriedades de String/array;
- `As `: tipos disponíveis, incluindo Type do projeto. Any é oferecido somente em parâmetro nativo ByRef; Date ainda não é implementado;
- `=`: valores predefinidos e constantes compatíveis com o destino reconhecido. Boolean oferece False/True; String oferece constantes textuais vb...; destinos numéricos oferecem constantes numéricas. Constantes visíveis do projeto também participam.

Não há Enum novo nesta entrega; são sugeridos os valores já existentes na linguagem. A lista não aparece ao digitar palavras comuns ou abrir parênteses. Também não aparece em comentários, Strings ou no editor somente leitura. Os gatilhos As/= não atravessam uma quebra de linha. As abre após o separador de espaço/tab, sem completar a própria palavra As como um tipo.

A filtragem ignora maiúsculas/minúsculas e considera o prefixo digitado. A inserção conserva a grafia canônica/declarada. Campos e tipos são resolvidos com o índice tolerante de declarações, incluindo escopos locais, parâmetros, campos aninhados e elementos de arrays. O código incompleto não precisa compilar para a assistência funcionar.

## Teclado da lista

A lista começa sem seleção, evitando aceitar um valor apenas por digitar um separador comum. **Cima/Baixo** selecionam o item.

Com um item selecionado:

| Tecla | Efeito |
| --- | --- |
| Enter | Confirma o nome e executa a quebra de linha normal do editor, preservando a indentação. |
| Espaço | Confirma o nome e insere um espaço. |
| Tab | Confirma somente o nome. |
| Escape | Fecha sem inserir. |

Sem seleção, Enter/Espaço/Tab mantêm a ação normal do editor. O mouse também pode escolher um item; o clique insere somente o nome.

Só o identificador é substituído, inclusive o restante de uma palavra parcialmente editada. A assistência não insere nem fecha parênteses. A confirmação e seu separador podem ser desfeitos juntos em um Undo.

## Assinaturas e ajuda contextual

Com o mouse parado sobre uma palavra durante **1 segundo**, aparece tooltip perto da palavra. Movimento, digitação, rolagem e mudança de foco cancelam a espera/tooltip. A tooltip mostra a assinatura; não é um painel automático de parâmetros ao digitar `(`.

Clicar numa palavra reconhecida atualiza a **Ajuda Contextual** com a documentação disponível: assinatura, parâmetros/opcionais, tipos, regras, limites e exemplo quando aplicável. Rotinas do projeto mostram seu cabeçalho, localização, escopo e comentários imediatamente anteriores. Declare conserva Lib/Alias, Ansi/Unicode e ByRef/ByVal, incluindo cabeçalhos continuados por `_`.

O catálogo cobre funções internas de Strings, matemática, filtros, tempo, layout binário e ponteiros, constantes, palavras-chave, tipos e propriedades. A consulta é estática e não chama rotinas, intrínsecas ou DLLs.

## Valores apenas na pausa

Valores são anexados à tooltip/ajuda somente quando o Engine e o snapshot do depurador confirmam a pausa. São lidos os dados já capturados: variáveis, parâmetros/locais ativos, campos, elementos de arrays e entradas congeladas. Um array inteiro mostra seus limites e quantidade de elementos.

Locais de uma rotina inativa não recebem valores de outro escopo. Quando um global está encoberto no snapshot por um local homônimo, seu valor não é apresentado como se fosse o global. Não há avaliação livre de expressões nem chamadas nativas para inspeção. Ao continuar ou parar, a tooltip é fechada e os valores da ajuda são removidos.

## Execução, pausa e passo na barra — regra revisada

Ordem: **Abrir / Salvar / Executar-Pausar-Continuar (F5) / Passo (F8) / Parar (F12)**.

- F5 executa quando parado, solicita pausa durante execução e continua quando pausado; o botão muda de nome/ícone/função.
- Passo (F8) é separado: pausado, avança uma instrução; durante execução fica desabilitado e não solicita pausa.
- F12 substitui F6 para parar e liberar saídas.
- F5/F8/F12 locais agem apenas ao soltar; autorrepetição não dispara ações. Contrato completo: [EXECUTION_KEYS.md](EXECUTION_KEYS.md).
- Parado, F8 conserva a regra anterior: executa um ciclo e pausa antes da primeira instrução executável do segundo, salvo breakpoint anterior.

O botão 1 ciclo permanece no rodapé. Declarações não viram paradas de passo. Publicação de saídas, snapshots, exclusão da pausa do orçamento e descanso mínimo de 1 ms permanecem conforme IDE_DEBUG.md. Uma DLL síncrona em andamento deve retornar antes da próxima parada BASIC.

## Verificação

A suíte própria exercita gatilhos, tipos/escopos/campos/arrays, valores predefinidos, comentários/literais, substituição de token, teclas e Undo, ausência de parênteses automáticos, timer de hover e ajuda por clique. O smoke da IDE confere o botão entre Executar/Parar, pausa em execução, passo pausado e valores somente no snapshot pausado, sem confundir locais inativos com globais.

A verificação completa e a distribuição portátil continuam sendo geradas por scripts/verify.py, scripts/package.py e scripts/check_portable.py. A sessão portátil do usuário é preservada.
