#include "LanguageAssist.h"
#include "Core/ProcessService.h"
#include <QRegularExpression>

namespace basic {
const QVector<HelpEntry>& helpCatalog(){
    static const auto entries=[] {
        QVector<HelpEntry> out;
        auto add=[&](QString name,QString signature,QString description,QString example=QString(),QString type=QString(),bool predefined=false){out.push_back({name,signature,description,example,type,predefined});};
        add("AddressOf","AddressOf Rotina","Seleciona a função para Thread.Execute ou Timer.Execute. Use Function Nome(ByVal X As Long) As Long.");
        add("UDP","UDP / Dim U As New UDP","Datagramas IPv4 binários ou de texto. Instâncias têm configuração e fila independentes; Listener ativa a recepção em segundo plano.","UDP.LocalPort = 5000\nUDP.Listener = True","UDP");
        add("Processes","Processes","Lista e localiza processos do Windows por trecho do nome do executável.","Pid = Processes.Find(\"notepad\")");
        add("Joystick","Joystick / Public P2 As New Joystick","Controle físico via SDL3 com FFB DirectInput. A instância padrão Joystick já inicia vinculada ao 1º controle conectado; demais controles usam As New Joystick com Attach, AttachById ou AttachByPath.","If Joystick.Connected Then Mouse.X = Joystick.X\nPublic P2 As New Joystick\nP2.Attach(2)","Joystick");
        add("XInput","XInput / Public P2 As New XInput","Controle físico XInput nativo do Windows (slots 1..4), com gatilhos independentes, vibração persistente (LeftMotor/RightMotor) e bateria. A instância padrão XInput nasce em Attach(1); demais instâncias usam As New XInput e Attach(Slot).","If XInput.Connected Then\n    Mouse.X = XInput.LeftStickX : Mouse.Y = XInput.LeftStickY\n    XInput.LeftMotor = XInput.LeftTrigger\nEnd If","XInput");
        add("XInputSubType","XInputSubType","Subtipo do controle XInput (Gamepad, Wheel, ArcadeStick, FlightStick, DancePad, Guitar, DrumKit etc.).","If XInput.SubType = XInputSubType.Gamepad Then ...");
        add("XInputBatteryType","XInputBatteryType","Tipo de alimentação/bateria do controle XInput (Disconnected, Wired, Alkaline, NiMH, Unknown).","If XInput.BatteryType = XInputBatteryType.Wired Then ...");
        add("XInputBatteryLevel","XInputBatteryLevel","Nível de bateria do controle XInput (Empty, Low, Medium, Full).","If XInput.BatteryLevel = XInputBatteryLevel.Low Then ...");
        add("DualShock","DualShock / Public P2 As New DualShock","Controles PlayStation (DualShock 3/PS3, DualShock 4/PS4 e DualSense/PS5) via SDL3 HIDAPI (slots 1..4), com botões PlayStation, gatilhos L2/R2, acelerômetro/giroscópio, touchpad 2 dedos, vibração e Lightbar RGB. A instância padrão DualShock nasce em Attach(1).","If DualShock.Connected Then\n    Mouse.X = DualShock.LeftStickX : Mouse.Y = DualShock.LeftStickY\n    DualShock.SetLed(0, 128, 255)\nEnd If","DualShock");
        add("DualShockModel","DualShockModel","Modelo do controle PlayStation conectado (Unknown, DualShock3, DualShock4, DualSense).","If DualShock.Model = DualShockModel.DualSense Then ...");
        add("VirtualJoy","VirtualJoy / Public V2 As New VirtualJoy","Joystick virtual vJoy. A instância padrão VirtualJoy vincula-se automaticamente ao ID 1; demais instâncias usam As New VirtualJoy e Attach(Id). Publica eixos, botões e POV ao fim do ciclo e lê FFB no snapshot.","VirtualJoy.X = Joystick.X\nPublic V2 As New VirtualJoy\nIf VirtualJoy.Available Then V2.Attach(2)","VirtualJoy");
        add("VirtualJoyAxis","VirtualJoyAxis","Identifica eixos nas consultas HasAxis e no método SetAxis.");
        add("VirtualJoyPovType","VirtualJoyPovType","Tipos retornados por PovType: ausente, discreto ou contínuo.");
        add("FfbEffectKind","FfbEffectKind","Tipos de efeito de Force Feedback (Joystick.FFB e VirtualJoy.FFB). Consulte FFB.Supports antes de depender de um efeito.");
        add("MemoryKind","MemoryKind","Seleciona a medida de memória retornada em bytes por Processes.Memory.","Bytes = Processes.Memory(Pid, MemoryKind.Private)");
        add("ProcessAccess","ProcessAccess","Seleciona o acesso em Process.Open ou para o próximo Process.Start por LaunchAccess.","App.LaunchAccess = ProcessAccess.Observe");
        add("Process","Process / Dim App As New Process","Inicia um executável ou acompanha um PID com um handle próprio.","App.Start()","Process");
        add("Windows","Windows","Localiza janelas visíveis e permite consultar título, PID e geometria, ativar ou mover.","Debug.Print(Windows.Title())");
        add("WindowState","WindowState","Estados de exibição usados em Windows.SetState.","Windows.SetState(Hwnd, WindowState.Restore)");
        add("Gui","Gui / Dim Painel As New Gui","Janela Win32 leve com controles tipados (Create.*), overlays transparentes e Canvas double-buffered sem flicker.","With Overlay\n    .Borderless = True\n    .TopMost = True\n    .Create.Label(\"Hud\")\n    .Show()\nEnd With","Gui");
        add("GuiAlign","GuiAlign","Alinhamento horizontal de texto em controles Label.","Overlay.Label(\"Hud\").Align = GuiAlign.Center");
        add("GuiAnchor","GuiAnchor","Os 9 quadrantes da tela para posicionar janelas com Gui.Anchor.","Overlay.Anchor(GuiAnchor.TopRight, 20)");
        add("Dialog","Dialog","Singleton de diálogos Win32 (Message, OpenFile, SaveFile, SelectFolder, Color e InputBox com máscara, validação, ComboBox/Lista e autocompletar) em modo bloqueante cooperativo ou assíncrono.","Arq = Dialog.OpenFile(\"Abrir perfil\", \"INI (*.ini)|*.ini\")");
        add("DialogButtons","DialogButtons","Combinações de botões para Dialog.Message / StartMessage.","Dialog.Message(\"Salvar?\", \"Aviso\", DialogButtons.YesNo, DialogIcon.Question)");
        add("DialogIcon","DialogIcon","Ícones exibidos em Dialog.Message / StartMessage.","Dialog.Message(\"Falha\", \"Erro\", DialogButtons.Ok, DialogIcon.Error)");
        add("DialogResult","DialogResult","Códigos de retorno de Dialog.Message e Dialog.Result.","If Dialog.Result = DialogResult.Yes Then ...");
        add("DialogInputMode","DialogInputMode","Modo de entrada da InputBox em Dialog.InputMode.","Dialog.InputMode = DialogInputMode.Combo");
        add("DialogValidation","DialogValidation","Validação aplicada antes de liberar OK na InputBox em Dialog.Validation.","Dialog.Validation = DialogValidation.Date");
        add("Controls","Controls","Localiza controles Win32 por ID, lê ou altera texto e aciona botões.","Campo = Controls.FindById(Janela, 101)");
        add("Clipboard","Clipboard","Área de transferência do Windows: consulte formatos, leia e escreva texto Unicode ou salve uma imagem.","If Clipboard.GetFormat(vbCFText) Then Debug.Print(Clipboard.GetText())");
        const QVector<QPair<QString,int>> clipboardFormats{{"vbCFText",1},{"vbCFBitmap",2},{"vbCFMetafile",3},{"vbCFDIB",8},{"vbCFPalette",9},{"vbCFUnicodeText",13},{"vbCFEMetafile",14},{"vbCFFiles",15},{"vbCFDIBV5",17},{"vbCFLink",-16640},{"vbCFRTF",-16639}};
        for(const auto& format:clipboardFormats)add(format.first,format.first+" As Long = "+QString::number(format.second),"Identificador de formato para Clipboard.GetFormat.","Clipboard.GetFormat("+format.first+")","Long",true);
        add("Timer","Timer / Dim T As New Timer","Cronômetro com disparos periódicos opcionais ao fim do Loop. Interval e Elapsed em milissegundos.","Timer.Interval = 100\nTimer.Execute = AddressOf PiscaLEDs\nTimer.Start","Timer");
        add("vbTimerCancel","vbTimerCancel As Long = -1","Retorne esta constante no callback para parar apenas o Timer que o chamou. O retorno fica em LastReturn.","Return vbTimerCancel","Long",true);
        add("Thread","Thread / Dim W As New Thread","Tarefa concorrente com instância padrão e uma fila de mensagens em cada direção. Configure Execute e Value antes de Start.","Thread.Execute = AddressOf Calcular\nThread.Value = 35\nThread.Start","Thread");
        add("Worker","Worker","Representa a execução corrente, dentro da Function vinculada a Thread.Execute. Não precisa ser instanciado.","If Worker.Cancelled Then Return X");
        add("LSet","LSet Destino = Origem","Copia os bytes iniciais de números, arrays de largura fixa e Types até o menor tamanho. O sufixo do destino e os limites do array são preservados. Valida antes de gravar.","LSet Cabecalho = Pacote");
        add("With","With alvo\n    .Membro = valor\nEnd With","Abre um bloco de acesso abreviado aos membros do alvo usando ponto inicial (.Propriedade, .Metodo()). Avalia o alvo uma única vez na entrada do bloco e suporta aninhamento.","With Split\n    .Delimiter = \",\"\n    .Text = Linha\nEnd With");
        add("RotL","RotL(valor, quantidade As Long)","Rotação circular à esquerda na largura de valor (Byte, Short, Integer ou Long). Conserva o tipo; reduz a quantidade não negativa módulo a largura.","RotL((Byte)0x81, 1) // 0x03");
        add("RotR","RotR(valor, quantidade As Long)","Rotação circular à direita na largura de valor (Byte, Short, Integer ou Long). Conserva o tipo; reduz a quantidade não negativa módulo a largura.","RotR((Byte)0x01, 1) // 0x80");
        add("RGB","RGB(r As Byte, g As Byte, b As Byte, Optional a As Byte = 255) As UInteger","Compõe uma cor ARGB de 32 bits no formato 0xAARRGGBB (padrão DarkGDK). Cada componente aceita valores inteiros de 0 a 255; o canal Alpha padrão é 255 (opaco). Pode ser usada em Const.","Cor = RGB(255, 0, 128) // 0xFFFF0080");
        for(const auto& name:QStringList{"HeapSort","ShellSort"}){
            QStringList signatures;for(const auto& type:QStringList{"Byte","Short","Integer","Long","Float","Double"})signatures<<name+"(ByRef valores() As "+type+", Optional inicio As Long = LBound(valores), Optional final As Long = UBound(valores))";
            add(name,signatures.join('\n'),"Ordena crescentemente o trecho inclusivo no proprio armazenamento do array. Limites omitidos usam LBound/UBound; indices fora da faixa geram erro 9, inicio maior que final gera erro 5. Nao produz valor. Implementacao C++ tipada, sem copia do array nem consultas de parada/orcamento no algoritmo. Como DLL, o tempo nativo e excluido do prazo BASIC e Parar aguarda a chamada terminar.",name+"(Valores())\n"+name+"(Valores(), -2, 5)");
        }
        add("HID","HID / Dim Disp As New HID","Objeto integrado para enumeração e comunicação HID no Windows (Input, Output e Feature Reports). Possui instância padrão HID e instâncias independentes com As New HID (até 16 conexões abertas simultaneamente). Stop/erro fecha automaticamente.","For Each Caminho As String In HID.Devices(0x2341, 0x8037)\n    Debug.Print(HID.Name(Caminho))\nNext Caminho","HID");
        add("Serial","Serial / Dim Com As New Serial","Objeto de comunicação serial para portas COM do Windows. Possui instância padrão Serial e instâncias independentes com As New Serial (até 16 portas abertas simultaneamente). Filas RX/TX de 65536 bytes e I/O em segundo plano; Stop/erro fecha automaticamente.","Serial.Open(\"COM8\", 115200)\nSerial.Write(\"HELLO\" & vbLf)","Serial");
        add("Bluetooth","Bluetooth","Objeto integrado para descoberta, pareamento e gerenciamento Bluetooth nativo do Windows (bthprops.cpl), incluindo pareamento automático de Wii Remote por SYNC (permanente) ou 1+2 (temporário) sem travar o Loop.","Bluetooth.PairWiimote(\"Auto\", 20)","Bluetooth");
        add("Audio","Audio","Objeto integrado para controle de áudio do Windows (WASAPI: volume geral, mudo, microfone, medidor Peak e volume por aplicativo) e reprodução polifônica assíncrona de WAV/MP3, bipes sintetizados e PCM16.","Audio.Volume = 60\nAudio.Beep(880, 150, 50, AudioWave.Sine)","Audio");
        add("Sound","Dim Som As New Sound","Instância controlável de faixa/efeito de áudio (WAV, MP3 ou array Short() PCM16) com volume, pan, velocidade, loop, pausa, posição e duração sem travar o Loop.","Dim Som As New Sound\nIf Som.Load(\"efeito.wav\") Then Som.Play()","Sound");
        add("AudioWave","AudioWave","Formas de onda sintetizadas aceitas por Audio.Beep (Sine, Square, Saw, Triangle).","Audio.Beep(440, 200, 50, AudioWave.Square)");
        add("Wiimote","Wiimote / Dim Controle As New Wiimote","Controle Wii Remote via HID. A instância padrão usa o slot 1; As New começa desvinculado e usa Attach(Slot).","If Wiimote.Connected And Wiimote.A Then Wiimote.Rumble = True","Wiimote");
        auto numeric=[&](QString name,QString args,QString description,QString example=QString()){add(name,name+"("+args+") As Double",description+" Argumentos numéricos finitos; resultado Double. Erros de domínio usam código 5; overflow, 6.",example,"Double");};
        for(const auto& name:QStringList{"Sin","Cos","Tan"})numeric(name,"angulo", "Ângulo em radianos. Use Radians ou DEG_TO_RAD para converter graus.",name+"(30 * DEG_TO_RAD)");
        for(const auto& name:QStringList{"Asin","Acos"})numeric(name,"valor", "Retorna ângulo em radianos. O valor deve estar entre -1 e 1.");
        numeric("Atan","valor","Arco tangente, em radianos.");numeric("Atan2","y, x","Direção do vetor (x,y), em radianos, considerando os quadrantes. O vetor (0,0) é inválido.","Degrees(Atan2(1, -1))");
        numeric("Sqrt","valor","Raiz quadrada; requer valor não negativo.","Sqrt(9)");numeric("Pow","base, expoente","Potência real; base negativa requer expoente inteiro. Pow(0,0)=1.");numeric("Sq","valor","Quadrado do valor.");numeric("Exp","valor","Exponencial de base e.");numeric("Log","valor","Logaritmo natural; requer valor positivo.");numeric("Log10","valor","Logaritmo decimal; requer valor positivo.");
        numeric("Radians","graus","Converte graus para radianos.");numeric("Degrees","radianos","Converte radianos para graus.");numeric("Hypot","x, y","Comprimento do vetor, evitando overflow intermediário desnecessário.","Hypot(3, 4)");
        numeric("Floor","valor","Arredonda em direção a menos infinito.");numeric("Ceil","valor","Arredonda em direção a mais infinito.");numeric("Round","valor","Arredonda metades para longe de zero; não é arredondamento bancário.","Round(-2.5) // -3");numeric("Trunc","valor","Remove a parte fracionária em direção a zero.");
        numeric("Map","valor, entradaMin, entradaMax, saidaMin, saidaMax, Optional limitar As Boolean = True","Mapeia linearmente entre faixas, inclusive invertidas. Limita por padrão; False permite extrapolar. A faixa de entrada não pode ter limites iguais.","Map(Joystick.X, -1, 1, 0, 100)");
        numeric("Lerp","a, b, t","Interpolação linear sem limitar t.");numeric("Wrap","valor, minimo, maximo","Normaliza para [minimo,maximo), exigindo minimo < maximo.");numeric("WrapAngle","angulo","Normaliza radianos para [-PI,PI).");numeric("AngleDelta","origem, destino","Menor deslocamento angular com sinal em [-PI,PI).");
        for(const auto& name:QStringList{"Abs","Min","Max","Clamp","DeadZone"}){
            QString args=name=="Abs"?"valor":name=="Min"||name=="Max"?"a, b":name=="Clamp"?"valor, minimo, maximo":"valor, zona";
            add(name,name+"("+args+")",name=="DeadZone"?"Remove a zona morta central e reescala o restante do eixo. Zona de 0 (inclusivo) a 1 (exclusivo).":name=="Clamp"?"Limita o valor entre os dois limites.":"Operação numérica sem histórico.");
        }
        for(const auto& name:QStringList{"Pressed","Released","PressCount","ReleaseCount","HeldTime","HeldDown"}){
            QString type=name=="PressCount"||name=="ReleaseCount"?"Long":name=="HeldTime"?"Double":"Boolean";
            add(name,name+"(entrada"+(name=="HeldDown"?", segundos":QString())+") As "+type,"Consulta o snapshot congelado do ciclo, sem consumir transições. A entrada deve ser uma propriedade física de tecla/botão, não uma variável Boolean. HeldTime/HeldDown usam segundos. Pressed/Released indicam bordas; PressCount/ReleaseCount contam as transições.",name+"(Keyboard.A"+(name=="HeldDown"?", 0.5":QString())+")",type);
        }
        add("Every","Every(segundos) As Boolean","Pulso periódico não bloqueante por ponto de chamada. Período positivo em segundos; primeira avaliação False. O resultado é estável no ciclo e não há rajada para recuperar períodos perdidos.","If Every(0.25) Then pulsos++","Boolean");
        for(const auto& name:QStringList{"Val","Left","Right","Mid","Trim","LTrim","RTrim","LCase","UCase","StrReverse","Len","LenB","Chr","Asc","Space","String","InStr","InStrRev","StrComp","Replace"}){
            QString args="texto As String",type="String",detail="Não modifica a String original. Respeita Option String Code. Posições BASIC começam em 1; Texto(indice) lê uma unidade como String. Use Len/LenB para os tamanhos.";
            if(name=="Val"){type="Double";detail="Procura o primeiro numero no texto: sinal adjacente, virgula/ponto decimal, expoente e milhares validados (1.234,56 ou 1,234.56). Um separador unico e decimal; grupos repetidos de tres sao milhares. Sem numero retorna 0; overflow gera erro 6. Nao altera o texto; casts exigem numero decimal completo com ponto.";}
            else if(name=="Left"||name=="Right"){args+=", quantidade";detail+=" Retorna caracteres do início/final; quantidade não negativa.";}
            else if(name=="Mid"){args+=", inicio, Optional quantidade";detail+=" Retorna a partir de inicio; quantidade omitida vai até o final.";}
            else if(name=="Trim"||name=="LTrim"||name=="RTrim")detail+=" Remove espaços ASCII das extremidades correspondentes.";
            else if(name=="LCase"||name=="UCase")detail+=" Conversão de caixa com os serviços NLS do Windows.";
            else if(name=="StrReverse")detail+=" Inverte a ordem dos caracteres.";
            else if(name=="Len"||name=="LenB"){type="Long";detail+=name=="Len"?" Quantidade de unidades armazenadas (8 bits ANSI, 16 bits Unicode), incluindo NULs internos.":" Quantidade de bytes de dados do cabeçalho, sem os 4 bytes do cabeçalho e sem terminador.";}
            else if(name=="Chr"){args="codigo";detail="Converte código ANSI da página do Windows de 0 a 255 para a codificação configurada.";}
            else if(name=="Asc"){type="Long";detail="Código ANSI da página do Windows do primeiro caractere; texto não vazio e representável.";}
            else if(name=="Space"){args="quantidade";detail="Cria a quantidade não negativa de espaços; limite de String de 1 MiB.";}
            else if(name=="String"){args="quantidade, caractere";detail="Repete um caractere de texto ou código ANSI. Quantidade não negativa; limite de 1 MiB.";}
            else if(name=="InStr"){args="texto, busca\nInStr(Optional inicio = 1, texto, busca, Optional compare = vbBinaryCompare)";type="Long";detail+=" Busca direta; retorna posição ou zero. Compare aceita vbBinaryCompare, vbTextCompare ou vbUseCompareOption.";}
            else if(name=="InStrRev"){args="texto, busca, Optional inicio = -1, Optional compare = vbBinaryCompare";type="Long";detail+=" Busca reversa; retorna posição ou zero.";}
            else if(name=="StrComp"){args="a As String, b As String, Optional compare = vbBinaryCompare";type="Long";detail+=" Comparação retorna -1, 0 ou 1.";}
            else if(name=="Replace"){args="texto, busca, substituto, Optional inicio = 1, Optional quantidade = -1, Optional compare = vbBinaryCompare";detail+=" Substitui ocorrências; -1 significa todas.";}
            QString signature=name+"("+args+") As "+type;
            if(name=="InStr")signature="InStr(texto, busca) As Long\nInStr(Optional inicio = 1, texto, busca, Optional compare = vbBinaryCompare) As Long";
            add(name,signature,detail,{},type);
        }
        for(const auto& name:QStringList{"LBound","UBound"})add(name,name+"(array) As Long","Retorna o limite inclusivo inferior/superior do array, sem percorrê-lo.",{},"Long");
        add("SizeOf","SizeOf(tipo ou armazenamento) As Long","Tamanho físico em bytes de tipo, array ou armazenamento fixo. Byte8, Short16, Integer32, Long64; Type usa Pack 1 por padrão.","SizeOf(Integer) // 4","Long");
        add("OffsetOf","OffsetOf(Tipo, caminho As String) As Long","Offset em bytes do campo, inclusive aninhado, segundo o Pack do Type.","OffsetOf(Pacote, \"Valor\")","Long");
        for(const auto& name:QStringList{"WriteBytes","ReadBytes"})add(name,name+"(valor, buffer() As Byte, Optional BigEndian As Boolean = False)","Serialização explícita do armazenamento fixo. Little-endian por padrão; BigEndian=True inverte a ordem por campo/elemento. ReadBytes valida o candidato antes de alterar o destino.");
        for(const auto& name:QStringList{"AnsiPtrToString","UnicodePtrToString"})add(name,name+"(ponteiro As Long) As String","Copia até NUL o texto apontado por memória nativa válida; ponteiro zero retorna String vazia. ANSI usa ACP do Windows; Unicode usa UTF-16. Não libera a memória externa. O conversor deve coincidir com Option String Code; não há conversão automática entre padrões.",{},"String");
        for(const auto& name:QStringList{"PI","HALF_PI","TWO_PI","DEG_TO_RAD","RAD_TO_DEG","EULER"})add(name,name+" As Double","Constante matemática somente leitura. PI, PI/2, 2*PI, PI/180, 180/PI e número e, respectivamente.",{},"Double",true);
        add("True","True As Boolean","Verdadeiro lógico. Boolean não se mistura implicitamente com números.",{},"Boolean",true);add("False","False As Boolean","Falso lógico. Boolean não se mistura implicitamente com números.",{},"Boolean",true);
        for(const auto& name:QStringList{"vbBinaryCompare","vbTextCompare","vbUseCompareOption"})add(name,name+" As Long",name=="vbTextCompare"?"Comparação textual (1), usando NLS no Windows.":name=="vbBinaryCompare"?"Comparação binária (0).":"Padrão de comparação (-1); atualmente binário.",{},"Long",true);
        for(const auto& name:QStringList{"vbCr","vbLf","vbCrLf","vbNewLine","vbTab","vbNullString","vbNullChar","vbBack","vbFormFeed","vbVerticalTab"})add(name,name+" As String","Constante textual BASIC somente leitura; respeita a codificação configurada e suas restrições.",{},"String",true);
        const QVector<QPair<QString,QString>> types{{"Byte","Inteiro de 8 bits sem sinal: 0..255."},{"Short","Inteiro de 16 bits com sinal: -32768..32767."},{"Integer","Inteiro de 32 bits com sinal: -2147483648..2147483647."},{"Long","Inteiro de 64 bits com sinal."},{"Float","Ponto flutuante IEEE-754 de 32 bits."},{"Double","Ponto flutuante IEEE-754 de 64 bits."},{"Boolean","Valor lógico True/False; representação binária de 1 byte (0/1)."},{"Any","Parametro escalar generico em Sub/Function BASIC, ByVal ou ByRef. Cada chamada conserva o tipo concreto; VarType/TypeName inspecionam esse tipo. Em Declare, Any e ByRef para armazenamento fixo."}};
        for(const auto& pair:types){auto detail=pair.second;if(QStringList{"Byte","Short","Integer","Long","Float","Double"}.contains(pair.first))detail+=" Cast ("+pair.first+")Texto aceita numero decimal completo com ponto e expoente, espacos externos opcionais. Inteiros truncam para zero sem intermediario Double. Texto invalido: erro 13; overflow: 6. Val(Texto) procura um numero em texto misto e aceita virgula/milhares.";add(pair.first,pair.first,detail);}
        add("ReDim","ReDim [Preserve] nome(inicio To final)","Dimensiona array declarado com (). Limites inteiros inclusivos em runtime. Sem Preserve reinicializa; Preserve conserva o prefixo e exige o mesmo limite inferior. Erro 9 em limites invalidos; erro 10 se enumeracao/referencia/chamada nativa estiver usando o buffer.","Dim valores() As Double\nReDim valores(0 To 99)\nReDim Preserve valores(0 To 199)");
        add("Preserve","ReDim Preserve nome(inicio To final)","Conserva os elementos existentes, inicializa a parte nova e descarta o excedente ao reduzir. Mudanca de limite inferior gera erro 9. Falha nao altera o array anterior.");
        add("Each","For Each valor As Tipo In array\n    // corpo\nNext [valor]","Visita uma copia de cada elemento em ordem crescente dos indices. Tipo deve coincidir exatamente. Declaracao inline segue escopo Dim da rotina/Loop; sem As usa variavel existente. Exit For encerra. Array sem dimensoes nao itera. Nao permite ReDim enquanto a enumeracao esta ativa.");
        add("In","For Each valor As Tipo In array","Indica o array inteiro ou campo array enumerado; a fonte e capturada uma vez.");
        add("New","Dim nome As New Split\nDim nome As New Stream","Cria uma instancia independente de objeto ou classe quando a declaracao e executada. No Loop conserva entre ciclos; Dim local cria por chamada e Static conserva. ByVal copia a referencia, ByRef pode reatribuir.");
        add("Format","Format(valor As Any, mascara As String) As String","Formata Date com d/dd, m/mm, yy/yyyy, h/hh (24h), n/nn (minutos), s/ss e f/ff/fff. Numeros usam 0 obrigatorio, # opcional, milhares e decimal pela mascara, arredondamento decimal de metades para longe de zero; ate 30 casas. Aceita literais entre aspas, porcentagem e secoes positivo;negativo;zero. Erro 5 em mascara invalida; 13 em tipo incompativel.","Format(Data, \"dd/mm/yyyy hh:nn\")\nFormat(Valor, \"#.###,00\")","String");
        add("VarType","VarType(valor As Any) As Long","Tipo concreto do valor, preservando Byte/Short/Integer/Long/Float/Double e Date, inclusive em parametros Any. Use Select Case com constantes vbByte, vbInteger, vbDate etc.",{},"Long");
        add("TypeName","TypeName(valor As Any) As String","Nome do tipo concreto; tipos nativos tem grafia canonica e Type do usuario usa o nome interno.",{},"String");
        for(const auto& name:QStringList{"vbCurrency","vbByte","vbShort","vbInteger","vbLong","vbFloat","vbDouble","vbDate","vbString","vbBoolean","vbObject","vbUserDefinedType"})add(name,name+" As Long","Codigo de tipo para Select Case VarType(valor). Os nomes seguem os tipos do ScriptPIE; Integer tem 32 bits e Long 64.",{},"Long",true);
        add("Currency","Currency","Ponto fixo decimal: int64 com escala 10000 e quatro casas. Faixa -922337203685477.5808..922337203685477.5807. Operacoes + - * / com Currency/inteiros; multiplicacao/divisao arredondam metades para longe de zero. Float/Double precisam de conversao explicita nas operacoes. Cast textual puro usa ponto decimal; Format preserva todos os digitos.");
        add("Date","Date","Tipo especial de Double de 64 bits, OLE desde 30/12/1899; anos 0100..9999. Data/hora sem fuso. Watch e (String) usam ISO; (Double)Date consulta o serial e (Date)numero valida-o. Texto exige DateTime com ordem explicita. Soma/subtracao em dias; Date-Date retorna Double cronologico.");
        add("DateTime","DateTime(texto As String, ordem As Long) As Date","Converte data completa com ordem obrigatoria vbDayFirst (DMY), vbMonthFirst (MDY) ou vbYearFirst (YMD). Ano de quatro digitos. Separadores / - . consistentes; horario opcional HH:mm[:ss[.fff]]. Calendario estrito: 31/02, hora 24 e ano fora de 0100..9999 geram erro 5. Sem normalizacao ou locale.","DateTime(\"12/12/2012 15:15:15\", vbDayFirst)","Date");
        add("DateSerial","DateSerial(ano As Long, mes As Long, dia As Long) As Date","Constroi uma data Gregoriana valida a meia-noite, sem normalizar componentes invalidos.",{},"Date");
        add("TimeSerial","TimeSerial(hora As Long, minuto As Long, segundo As Long, Optional milissegundo As Long = 0) As Date","Horario na data base 30/12/1899; hora 0..23, minuto/segundo 0..59 e ms 0..999. Pode somar a DateSerial.",{},"Date");
        add("Now","Now() As Date","Data/hora local atual do relogio de parede, sem fuso embutido. Consultada a cada chamada; nao e o relogio monotono System.Elapsed.",{},"Date");
        for(const auto& name:QStringList{"Year","Month","Day","Hour","Minute","Second"})add(name,name+"(valor As Date) As Long","Consulta o componente da data/hora, incluindo seriais OLE negativos, sem alterar o valor.",{},"Long");
        for(const auto& name:QStringList{"vbDayFirst","vbMonthFirst","vbYearFirst"})add(name,name+" As Long",name=="vbDayFirst"?"Ordem dia/mes/ano (0) para DateTime.":name=="vbMonthFirst"?"Ordem mes/dia/ano (1) para DateTime.":"Ordem ano/mes/dia (2) para DateTime.",{},"Long",true);
        add("Pack","Type Nome Pack 1 | 2 | 4 | 8","Alinhamento máximo dos campos de Type. Pack 1 é o padrão e não insere padding interno ou final. Use Pack explícito para acompanhar uma ABI externa.");
        add("Code","Option String Code ANSI | Unicode","ANSI usa unidades de 8 bits; Unicode usa UTF-16 de 16 bits e é o padrão. Cabeçalho DWORD de tamanho em bytes e terminador externo ao comprimento. NUL interno não encurta a String. A fonte continua UTF-8.");
        const QVector<QPair<QString,QString>> words{{"Dim","Dim nome As Tipo\nDeclara variável persistente no Loop; em rotina é local à chamada."},{"Static","Static nome As Tipo\nVariável local da rotina que conserva o valor entre chamadas."},{"Const","Const nome As Tipo = expressaoConstante\nConstante imutável; admite referências adiantadas e detecta ciclos."},{"As","As Tipo\nDefine o tipo de variável, campo, parâmetro ou retorno."},{"Type","Type Nome\n    Campo As Integer\nEnd Type\nLayout fixo com Pack 1 por padrão. Pack 2/4/8 explícito; String dinâmica não pode ser campo."},{"Function","Function Nome(parametros) As Tipo\n    Return valor\nEnd Function\nByRef é padrão; ByVal copia. Return ou atribuição ao nome define o resultado."},{"Sub","Sub Nome(parametros)\n    // corpo\nEnd Sub\nRotina sem resultado; Exit Sub retorna ao chamador."},{"Declare","Declare [Ansi|Unicode] Function Nome Lib \"arquivo.dll\" [Alias \"Export\"] (parametros) As Tipo\nTambém aceita Sub. ANSI/ACP é padrão; Unicode usa UTF-16. O padrão da declaração deve coincidir com Option String Code; incompatibilidade gera erro de compilação 1005. ByRef String usa endereço original e preserva o tamanho após escrita de NUL. DLL síncrona; Parar aguarda retorno."},{"Lib","Lib \"arquivo.dll\"\nIdentifica a biblioteca de um Declare; resolução sob demanda."},{"Alias","Alias \"Export\"\nNome exportado exato da DLL; respeita a grafia."},{"Ansi","Declare Ansi ...\nOption String Code ANSI usa unidades de 8 bits. Declare Ansi usa char* e deve coincidir com a opção; Ansi é o padrão do Declare."},{"Unicode","Declare Unicode ...\nOption String Code Unicode é o padrão do script: unidades UTF-16 de 16 bits. Declare Unicode usa wchar_t*, cabeçalho DWORD de bytes e NUL de 16 bits."},{"Public","Public Declare ...\nQualificador aceito em Declare."},{"Private","Private Declare ...\nQualificador aceito em Declare."},{"ByRef","ByRef parametro As Tipo\nModo padrão; referencia o armazenamento original e exige tipo exato. String em Declare fornece o armazenamento original; referências repetidas compartilham o endereço. Novo NUL não altera o tamanho do cabeçalho."},{"ByVal","ByVal parametro As Tipo\nCopia o argumento, preservando o original. Any ByVal é proibido em Declare."},{"Optional","Optional ByVal parametro As Tipo = constante\nParâmetro opcional exige valor padrão constante."},{"If","If condicao Then\n    // verdadeiro\nElse\n    // falso\nEndIf\nTambém aceita If curto. Condição requer Boolean."},{"Then","If condicao Then instrução\nIntroduz o ramo verdadeiro do If."},{"Else","Else\nIntroduz o ramo falso do If em bloco."},{"EndIf","EndIf\nFecha o If em bloco."},{"For","For indice = inicio To fim Step passo\n    // corpo\nNext indice\nLimites inclusivos; Step padrão 1. Exit For encerra o laço."},{"To","For ... To limite\nLimite inclusivo; também usado em limites de arrays e intervalos de Case."},{"Step","For ... Step passo\nDefine o incremento do For."},{"Next","Next indice\nAvança o For correspondente."},{"While","While condicao\n    // corpo\nWend\nTesta antes; orçamento/cancelamento limitam laços infinitos."},{"Wend","Wend\nRetorna ao teste do While."},{"Do","Do [While|Until condicao]\n    // corpo\nLoop [While|Until condicao]\nTeste antes ou depois; Exit Do encerra o Do mais próximo."},{"Loop","Loop [While|Until condicao]\nFecha o Do, com pós-teste opcional."},{"Until","Do Until condicao\n    // corpo\nLoop\nRepete até a condição ser verdadeira."},{"Select","Select Case expressao\n    Case 1, 2\n    Case 3 To 5\n    Case Is > 10\n    Case Else\nEnd Select\nExecuta somente o primeiro ramo correspondente."},{"Case","Case valor | inicio To fim | Is comparacao | Else\nRamo de Select Case; sem fall-through."},{"Is","Case Is >= limite\nComparação em Select Case."},{"End","End Sub / End Function / End Type / End Select\nFecha a estrutura correspondente."},{"Return","Return [valor]\nRetorna da rotina; Function deve produzir um resultado compatível."},{"Exit","Exit Sub / Exit Function / Exit For / Exit Do\nEncerra a rotina ou o laço correspondente."},{"Call","Call Nome(argumentos)\nChama uma rotina. Também são aceitas chamadas com parênteses sem Call."},{"Inc","Inc variavel\nSoma 1; equivalente a variavel++."},{"Dec","Dec variavel\nSubtrai 1; equivalente a variavel--."},{"GoTo","GoTo Rotulo\nSalta dentro da mesma rotina/documento. Não entra em blocos estruturados nem atravessa rotinas."},{"On","On Error GoTo Tratador\nOn Error Resume Next\nOn Error GoTo 0\nConfigura tratamento de erros recuperáveis. Erros fatais continuam interrompendo."},{"Error","On Error ...\nErr.Number/Description/Line/Column/Document/Source informam a origem; Err.Clear limpa o erro recuperável."},{"Resume","Resume | Resume Next | Resume Rotulo\nRetoma o erro tratado, avança ou escolhe um ponto de continuação."},{"Option","Option String Code ANSI | Unicode\nDefine a codificação de String. Unicode UTF-16 é padrão; fonte da IDE permanece UTF-8."},{"And","a And b\nBoolean: curto-circuito; inteiros: bit a bit. Não mistura Boolean/número."},{"Or","a Or b\nBoolean: curto-circuito; inteiros: bit a bit. Não mistura Boolean/número."},{"Xor","a Xor b\nOu exclusivo lógico/bit a bit, com avaliação dos dois lados."},{"Not","Not valor\nNegação lógica ou inversão dos bits, preservando a largura do inteiro."},{"Mod","a Mod b\nResto inteiro com sinal do dividendo; divisor zero gera erro 11."}};
        add("ElseIf","ElseIf condicao Then","Ramo de um If em bloco. A condição Boolean só é avaliada se todos os testes anteriores forem falsos. Pode ser repetido antes do Else final.","If N < 0 Then\n    Sinal = -1\nElseIf N = 0 Then\n    Sinal = 0\nElse\n    Sinal = 1\nEnd If");
        for(const auto& pair:words){
            if(pair.first=="Public"){add("Public","Public Nome As Tipo [= valor] / Public Const Nome [As Tipo] = valor","Na Inicialização, torna a declaração visível no Loop e nas rotinas. Public Const é avaliada na compilação. Public também pode qualificar Declare na aba de rotinas.");continue;}
            if(pair.first=="If"){add("If","If condicao Then","Em bloco, aceita ElseIf e um Else final. Executa o primeiro ramo verdadeiro. Fecha com End If ou EndIf. A forma curta também é aceita.");continue;}
            if(pair.first=="EndIf"){add("EndIf","End If / EndIf","As duas grafias fecham o If em bloco.");continue;}
            if(pair.first=="End"){add("End","End If / End Sub / End Function / End Type / End Select","Fecha a estrutura correspondente. EndIf também fecha um If em bloco.");continue;}
            int newline=pair.second.indexOf('\n');add(pair.first,newline<0?pair.first:pair.second.left(newline),newline<0?pair.second:pair.second.mid(newline+1));
        }
        return out;
    }();
    return entries;
}
QVector<HelpEntry> objectMembers(const QString& object){
    QVector<HelpEntry> out;QString key=object.toCaseFolded();
    auto add=[&](QString name,QString type,QString description){out.push_back({name,object+"."+name+" As "+type,description,{},type,false});};
    auto vjMethod=[&](QString name,QString args,QString type,QString description){out.push_back({name,object+"."+name+"("+args+")"+(type.isEmpty()?QString():" As "+type),description,{},type,false});};
    if(key=="virtualjoy"){
        add("Installed","Boolean","Instalação do driver vJoy detectada.");
        add("Available","Boolean","DLL e driver vJoy operacionais e compatíveis.");
        for(const auto& name:QStringList{"Status","DriverVersion","DllVersion","LastError"})add(name,"String","Diagnóstico ou versão, somente leitura.");
        for(const auto& name:QStringList{"Count","Id","ButtonCount","PovCount"})add(name,"Long","Inventário ou capacidades do dispositivo adquirido.");
        add("Attached","Boolean","Indica se esta instância está vinculada a um ID vJoy.");
        add("Connected","Boolean","Indica se a instância continua vinculada a um ID vJoy; equivale a Attached.");
        add("FFB","VirtualJoyFfb","Force feedback recebido do jogo, congelado por ciclo.");
        for(const auto& axis:QStringList{"X","Y","Z","Rx","Ry","Rz","Slider","Dial","Wheel"})add(axis,"Double","Eixo normalizado em -1..1; escrita ignorada se o eixo estiver ausente.");
        for(int i=1;i<=128;++i)add("Button"+QString::number(i),"Boolean","Botão gravável; escrita ignorada se não estiver configurado.");
        vjMethod("Devices",{},"Long()","IDs configurados, inclusive ocupados, em ordem crescente.");
        vjMethod("DeviceStatus","Id As Long","String","Estado de um ID do inventário.");
        vjMethod("Refresh",{},{},"Solicita atualização do inventário sem adquirir.");
        vjMethod("Attach","Id As Long","Boolean","Vincula ou troca para um ID vJoy livre na Inicialização ou no Loop. Falha retorna False; tentativas malsucedidas no Loop são espaçadas.");
        vjMethod("Detach","Optional Id As Long",{},"Neutraliza e libera o ID vJoy vinculado à instância.");
        vjMethod("Reset","Optional Id As Long",{},"Neutraliza as saídas e conserva a posse.");
        vjMethod("HasAxis","Eixo As Long","Boolean","Consulta um eixo VirtualJoyAxis.");
        vjMethod("HasButton","Indice As Long","Boolean","Consulta um botão por índice base 1.");
        vjMethod("HasPov","Indice As Long","Boolean","Consulta um POV por índice base 1.");
        vjMethod("PovType","Indice As Long","Long","Retorna VirtualJoyPovType: None, Discrete ou Continuous.");
        vjMethod("SetAxis","Eixo As Long, Valor As Double",{},"Prepara a posição de eixo para o fim do ciclo.");
        vjMethod("SetButton","Indice As Long, Valor As Boolean",{},"Prepara o botão para o fim do ciclo.");
        vjMethod("SetPov","Indice As Long, Angulo As Double",{},"Prepara o POV em graus; -1 neutraliza.");
        return out;
    }
    if(key=="virtualjoyffb"){
        for(const auto& name:QStringList{"Supported","Synchronized","Enabled","Paused","Active","ForceValid"})add(name,"Boolean","Estado somente leitura do snapshot de FFB.");
        for(const auto& name:QStringList{"Gain","ForceX","ForceY","ForceMagnitude","ForceDirection"})add(name,"Double","Resultado do snapshot do FFB; verifique ForceValid antes de usar a força estimada.");
        add("Status","String","Diagnóstico da sincronização FFB.");add("EffectCount","Long","Quantidade de efeitos alocados.");
        vjMethod("Supports","Tipo As Long","Boolean","Consulta suporte ao tipo FfbEffectKind.");
        vjMethod("EffectId","Indice As Long","Long","ID real do efeito na posição base 1.");
        vjMethod("Effect","Id As Long","VirtualJoyEffect","Consulta um efeito pelo ID de bloco.");return out;
    }
    if(key=="virtualjoyeffect"||key=="virtualjoycondition"){
        if(key=="virtualjoyeffect"){
            for(const auto& name:QStringList{"Exists","Playing"})add(name,"Boolean","Estado do efeito.");
            for(const auto& name:QStringList{"Type","Duration","Period","AttackTime","FadeTime"})add(name,"Long","Tipo ou tempo em milissegundos.");
            for(const auto& name:QStringList{"Magnitude","Direction","Phase","Gain","Offset","StartMagnitude","EndMagnitude","AttackLevel","FadeLevel"})add(name,"Double","Parâmetro recebido do jogo. Consulte HasParameter.");
            vjMethod("HasParameter","Nome As String","Boolean","Indica se o parâmetro está disponível.");
            vjMethod("Condition","Eixo As Long","VirtualJoyCondition","Parâmetros condicionais do eixo X ou Y.");
        }else{add("Present","Boolean","Condição presente no snapshot.");add("CenterOffset","Double","Centro da condição.");}
        for(const auto& name:QStringList{"DeadBand","PositiveCoefficient","NegativeCoefficient","PositiveSaturation","NegativeSaturation"})add(name,"Double","Parâmetro condicional; acesso direto no efeito refere-se ao eixo X.");
        return out;
    }
    if(key=="ffboutput"){
        for(const auto& name:QStringList{"Supported","Acquired","Active"})add(name,"Boolean","Estado somente leitura do Force Feedback físico (DirectInput).");
        for(const auto& name:QStringList{"Enabled","Paused","AutoCenter"})add(name,"Boolean","Controle global do Force Feedback físico; gravável.");
        for(const auto& name:QStringList{"AxisCount","EffectCount"})add(name,"Long","Quantidade de eixos FFB ou efeitos manuais definidos.");
        add("Status","String","Estado da sessão DirectInput (Unavailable, Ready, Acquired, Lost, Disconnected, Error).");
        add("LastError","String","Último diagnóstico do DirectInput; vazio quando sem falha.");
        add("Gain","Double","Ganho global de 0 a 1 (padrão 1).");
        add("ForceX","Double","Força constante direta no eixo X (-1 a +1), persistente entre ciclos.");
        add("ForceY","Double","Força constante direta no eixo Y (-1 a +1), persistente entre ciclos; ignorada em 1 eixo.");
        for(const auto& name:QStringList{"ForceMagnitude","ForceDirection"})add(name,"Double","Resumo polar da força direta configurada (somente leitura).");
        vjMethod("Supports","Tipo As Long","Boolean","Consulta se o controle físico suporta o FfbEffectKind informado.");
        vjMethod("EffectId","Indice As Long","Long","ID real (1..255) do efeito manual na posição base 1.");
        vjMethod("Effect","Id As Long","FfbOutputEffect","Acessa ou define um efeito manual pelo ID (1 a 255).");
        vjMethod("SetForce","X As Double, Optional Y As Double = 0",{},"Define ForceX e ForceY juntos (-1 a +1), persistentes entre ciclos.");
        vjMethod("SetForcePolar","Magnitude As Double, Direction As Double",{},"Define a força direta em coordenadas polares (0° cima, 90° direita).");
        vjMethod("StopAll",{},{},"Para todos os efeitos ativos e zera ForceX/ForceY mantendo as definições.");
        vjMethod("Reset",{},{},"Para e destrói todos os efeitos, zera a força direta e restaura os padrões globais.");
        vjMethod("Clear",{},{},"Equivalente a Reset(): limpa todos os efeitos e restaura o estado neutro.");
        return out;
    }
    if(key=="ffboutputeffect"||key=="ffboutputcondition"){
        if(key=="ffboutputeffect"){
            for(const auto& name:QStringList{"Exists","Playing"})add(name,"Boolean","Estado do efeito manual (somente leitura).");
            for(const auto& name:QStringList{"Type","Duration","Period","AttackTime","FadeTime"})add(name,"Long","Tipo FfbEffectKind ou tempo em milissegundos (Duration = -1 significa infinito).");
            for(const auto& name:QStringList{"Magnitude","Direction","Phase","Gain","Offset","StartMagnitude","EndMagnitude","AttackLevel","FadeLevel","CenterOffset"})add(name,"Double","Parâmetro do efeito manual (gravável).");
            vjMethod("Condition","Eixo As Long","FfbOutputCondition","Parâmetros condicionais do eixo X ou Y (FfbAxis).");
            vjMethod("Start","Optional Loops As Long = 1",{},"Inicia ou reinicia o efeito (0 = infinito; 1..255 repetições).");
            vjMethod("StartSolo","Optional Loops As Long = 1",{},"Para outros efeitos manuais e inicia apenas este.");
            vjMethod("Stop",{},{},"Para a reprodução deste efeito mantendo seus parâmetros.");
            vjMethod("Free",{},{},"Para e remove este bloco de efeito.");
        }else{add("Present","Boolean","Indica se a condição deste eixo foi configurada (somente leitura).");add("CenterOffset","Double","Centro da condição (-1 a +1).");}
        for(const auto& name:QStringList{"DeadBand","PositiveCoefficient","NegativeCoefficient","PositiveSaturation","NegativeSaturation"})add(name,"Double","Parâmetro condicional; acesso direto no efeito refere-se ao eixo X.");
        return out;
    }
    if(key=="virtualjoyaxis"||key=="virtualjoypovtype"||key=="ffbaxis"||key=="ffbeffectkind"){
        const auto entries=key=="virtualjoyaxis"?QStringList{"X","Y","Z","Rx","Ry","Rz","Slider","Dial","Wheel"}:key=="virtualjoypovtype"?QStringList{"None","Discrete","Continuous"}:key=="ffbaxis"?QStringList{"X","Y"}:QStringList{"None","Constant","Ramp","Square","Sine","Triangle","SawtoothUp","SawtoothDown","Spring","Damper","Inertia","Friction","Custom"};
        for(const auto& name:entries)add(name,"Long","Constante da API VirtualJoy.");
        return out;
    }
    if(key=="xinput"){
        add("Count","Long","Quantidade de controles XInput conectados no momento (0..4). Somente leitura.");
        add("Attached","Boolean","True quando esta instância possui um slot XInput (1..4) configurado. Somente leitura.");
        add("Connected","Boolean","True quando Attached = True e o controle do slot está fisicamente conectado neste ciclo. Somente leitura.");
        add("Index","Long","Slot XInput vinculado (1..4 quando Attached = True; 0 quando desvinculado). Somente leitura.");
        add("LastError","String","Diagnóstico textual da última operação (vazio quando ok). Somente leitura.");
        add("SubType","Long","Subtipo XInputSubType do controle conectado. Somente leitura.");
        add("BatteryType","Long","Tipo de alimentação XInputBatteryType. Somente leitura.");
        add("BatteryLevel","Long","Nível de bateria XInputBatteryLevel. Somente leitura.");
        add("Wireless","Boolean","True quando o controle anuncia conexão sem fio. Somente leitura.");
        add("LeftStickX","Double","Analógico esquerdo X (-1.0 esquerda a +1.0 direita, sem deadzone implícita). Somente leitura.");
        add("LeftStickY","Double","Analógico esquerdo Y (-1.0 cima a +1.0 baixo, padronizado com Joystick.Y e Mouse.Y). Somente leitura.");
        add("RightStickX","Double","Analógico direito X (-1.0 esquerda a +1.0 direita, sem deadzone implícita). Somente leitura.");
        add("RightStickY","Double","Analógico direito Y (-1.0 cima a +1.0 baixo, padronizado com Joystick.Y e Mouse.Y). Somente leitura.");
        add("LeftTrigger","Double","Gatilho esquerdo independente (0.0 solto a +1.0 pressionado). Somente leitura.");
        add("RightTrigger","Double","Gatilho direito independente (0.0 solto a +1.0 pressionado). Somente leitura.");
        for(const auto& btn:QStringList{"A","B","X","Y","LeftShoulder","RightShoulder","LeftThumb","RightThumb","Up","Down","Left","Right","Start","Back","Guide"}){
            add(btn,"Boolean","Botão XInput somente leitura; compatível com Pressed, Released, PressCount, ReleaseCount, HeldTime e HeldDown.");
        }
        add("LeftMotor","Double","Motor esquerdo de baixa frequência (0.0 a 1.0), persistente entre ciclos; valores fora da faixa são limitados automaticamente.");
        add("RightMotor","Double","Motor direito de alta frequência (0.0 a 1.0), persistente entre ciclos; valores fora da faixa são limitados automaticamente.");
        vjMethod("DeviceConnected","Slot As Long","Boolean","True se o slot XInput (1..4) está conectado no momento, sem vincular.");
        vjMethod("DeviceSubType","Slot As Long","Long","Retorna XInputSubType do slot (1..4), ou Unknown se desconectado.");
        vjMethod("Attach","Slot As Long","Boolean","Vincula a instância ao slot XInput 1..4 (fora da faixa gera erro 5). Retorna True se conectado agora e mantém Attached = True mesmo se desconectado.");
        vjMethod("Detach",{},{},"Remove o vínculo e zera a vibração do slot se esta instância a controlava.");
        vjMethod("SetVibration","Left As Double, Right As Double",{},"Define LeftMotor e RightMotor juntos (0.0 a 1.0, persistentes entre ciclos).");
        vjMethod("StopVibration",{},{},"Zera LeftMotor e RightMotor (0.0).");
        return out;
    }
    if(key=="xinputsubtype"||key=="xinputbatterytype"||key=="xinputbatterylevel"){
        const auto entries=key=="xinputsubtype"?QStringList{"Unknown","Gamepad","Wheel","ArcadeStick","FlightStick","DancePad","Guitar","GuitarAlternate","DrumKit","GuitarBass","ArcadePad"}:key=="xinputbatterytype"?QStringList{"Disconnected","Wired","Alkaline","NiMH","Unknown"}:QStringList{"Empty","Low","Medium","Full"};
        for(const auto& name:entries)add(name,"Long","Constante da API XInput.");
        return out;
    }
    if(key=="dualshock"){
        add("Count","Long","Quantidade de controles PlayStation (PS3/PS4/PS5) conectados no momento (0..4). Somente leitura.");
        add("Attached","Boolean","True quando esta instância possui um slot DualShock (1..4) configurado. Somente leitura.");
        add("Connected","Boolean","True quando Attached = True e o controle do slot está fisicamente conectado neste ciclo. Somente leitura.");
        add("Index","Long","Slot DualShock vinculado (1..4 quando Attached = True; 0 quando desvinculado). Somente leitura.");
        add("Model","Long","Modelo DualShockModel do controle conectado (DualShock3, DualShock4, DualSense). Somente leitura.");
        add("ModelName","String","Nome legível do modelo conectado (\"DualShock 3\", \"DualShock 4\", \"DualSense\"). Somente leitura.");
        add("Name","String","Nome reportado pelo dispositivo/SDL3. Somente leitura.");
        add("VID","Long","Vendor ID USB/Bluetooth do controle (ex: &H054C para Sony). Somente leitura.");
        add("PID","Long","Product ID USB/Bluetooth do controle (ex: &H0268 PS3, &H09CC PS4, &H0CE6 PS5). Somente leitura.");
        add("Wireless","Boolean","True quando o controle está conectado via Bluetooth/sem fio. Somente leitura.");
        add("Charging","Boolean","True quando o controle está carregando ou conectado na carga. Somente leitura.");
        add("Battery","Long","Porcentagem de bateria (0..100, ou -1 quando indisponível). Somente leitura.");
        add("HasSensors","Boolean","True quando o controle reporta acelerômetro/giroscópio ativos. Somente leitura.");
        add("HasTouchpad","Boolean","True quando o controle possui touchpad (DualShock 4 / DualSense). Somente leitura.");
        add("NeedsDriver","Boolean","True quando um PS3 está conectado com o driver HidUsb padrão do Windows (requer DsHidMini). Somente leitura.");
        add("LastError","String","Diagnóstico textual da última operação ou aviso de driver (vazio quando ok). Somente leitura.");
        add("LeftStickX","Double","Analógico esquerdo X (-1.0 esquerda a +1.0 direita). Somente leitura.");
        add("LeftStickY","Double","Analógico esquerdo Y (-1.0 cima a +1.0 baixo, padronizado com Joystick.Y e Mouse.Y). Somente leitura.");
        add("RightStickX","Double","Analógico direito X (-1.0 esquerda a +1.0 direita). Somente leitura.");
        add("RightStickY","Double","Analógico direito Y (-1.0 cima a +1.0 baixo). Somente leitura.");
        add("L2","Double","Gatilho analógico esquerdo L2 (0.0 solto a +1.0 pressionado). Somente leitura.");
        add("R2","Double","Gatilho analógico direito R2 (0.0 solto a +1.0 pressionado). Somente leitura.");
        add("AccelX","Double","Acelerômetro eixo X em m/s² (quando HasSensors = True). Somente leitura.");
        add("AccelY","Double","Acelerômetro eixo Y em m/s² (quando HasSensors = True). Somente leitura.");
        add("AccelZ","Double","Acelerômetro eixo Z em m/s² (quando HasSensors = True). Somente leitura.");
        add("GyroX","Double","Giroscópio eixo X em rad/s (quando HasSensors = True). Somente leitura.");
        add("GyroY","Double","Giroscópio eixo Y em rad/s (quando HasSensors = True). Somente leitura.");
        add("GyroZ","Double","Giroscópio eixo Z em rad/s (quando HasSensors = True). Somente leitura.");
        add("Touch1Active","Boolean","True enquanto o 1º dedo estiver tocando o touchpad (PS4/PS5). Somente leitura.");
        add("Touch1X","Double","Posição X normalizada (0.0 a 1.0) do 1º dedo no touchpad. Somente leitura.");
        add("Touch1Y","Double","Posição Y normalizada (0.0 a 1.0) do 1º dedo no touchpad. Somente leitura.");
        add("Touch2Active","Boolean","True enquanto o 2º dedo estiver tocando o touchpad (PS4/PS5). Somente leitura.");
        add("Touch2X","Double","Posição X normalizada (0.0 a 1.0) do 2º dedo no touchpad. Somente leitura.");
        add("Touch2Y","Double","Posição Y normalizada (0.0 a 1.0) do 2º dedo no touchpad. Somente leitura.");
        for(const auto& btn:QStringList{"Cross","Circle","Square","Triangle","L1","R1","L2Button","R2Button","L3","R3","Up","Down","Left","Right","Share","Options","Select","Start","PS","Touchpad","Mute"}){
            add(btn,"Boolean","Botão DualShock somente leitura; compatível com Pressed, Released, PressCount, ReleaseCount, HeldTime e HeldDown.");
        }
        add("LeftMotor","Double","Motor esquerdo de baixa frequência (0.0 a 1.0), persistente entre ciclos.");
        add("RightMotor","Double","Motor direito de alta frequência (0.0 a 1.0), persistente entre ciclos.");
        add("LedR","Long","Componente vermelho (0..255) da barra de luz RGB (PS4/PS5).");
        add("LedG","Long","Componente verde (0..255) da barra de luz RGB (PS4/PS5).");
        add("LedB","Long","Componente azul (0..255) da barra de luz RGB (PS4/PS5).");
        vjMethod("DeviceConnected","Slot As Long","Boolean","True se o slot DualShock (1..4) está conectado no momento, sem vincular.");
        vjMethod("DeviceModel","Slot As Long","Long","Retorna DualShockModel do slot (1..4), ou Unknown se desconectado.");
        vjMethod("Attach","Slot As Long","Boolean","Vincula a instância ao slot DualShock 1..4 (fora da faixa gera erro 5). Retorna True se conectado agora.");
        vjMethod("Detach",{},{},"Remove o vínculo e zera a vibração do slot se esta instância a controlava.");
        vjMethod("SetVibration","Left As Double, Right As Double",{},"Define LeftMotor e RightMotor juntos (0.0 a 1.0, persistentes entre ciclos).");
        vjMethod("StopVibration",{},{},"Zera LeftMotor e RightMotor (0.0).");
        vjMethod("SetLed","R As Long, G As Long, B As Long",{},"Define a cor RGB (0..255) da barra de luz no PS4/PS5.");
        return out;
    }
    if(key=="dualshockmodel"){
        for(const auto& name:QStringList{"Unknown","DualShock3","DualShock4","DualSense"})add(name,"Long","Constante de modelo da API DualShock.");
        return out;
    }
    if(key=="files"){
        add("AppPath","String","Pasta do projeto .spie, com separador final. Vazia em um projeto ainda não salvo. Somente leitura.");
        add("LocalPath","String","Pasta do executável, com separador final. Somente leitura.");
        auto method=[&](QString name,QString args,QString type,QString description){
            out.push_back({name,object+"."+name+"("+args+") As "+type,description,{},type,false});
        };
        method("Dir","caminho As String, Optional filtro As String = \"*\"","String()","Lista nomes de arquivos e pastas no caminho absoluto. Aceita * e ? no filtro; sem recursão.");
        method("Drives",{},"String()","Lista as unidades visíveis ao processo, como C:\\.");
        method("Copy","origem As String, destino As String, Optional sobrescrever As Boolean = False","Boolean","Copia um arquivo entre caminhos absolutos. Sobrescrita requer True.");
        method("Move","origem As String, destino As String, Optional sobrescrever As Boolean = False","Boolean","Move ou renomeia um arquivo na mesma unidade. Sobrescrita requer True.");
        method("Size","caminho As String","Long","Tamanho do arquivo em bytes.");
        method("FileDateTime","caminho As String","Date","Data e hora UTC da última modificação do arquivo.");
        method("Name","caminho As String","String","Último componente do caminho absoluto, sem consultar o disco.");
        method("Extension","caminho As String","String","Última extensão, incluindo o ponto, sem consultar o disco.");
        method("Parent","caminho As String","String","Pasta pai do caminho absoluto, sem consultar o disco.");
        method("FreeSpace","caminho As String","Long","Bytes livres disponíveis em uma unidade ou pasta.");
        method("ReadString","caminho As String","String","Lê os bytes exatos do arquivo como String no modo do projeto. Sem conversão ou remoção de BOM.");
        method("WriteString","caminho As String, texto As String, Optional sobrescrever As Boolean = False","Boolean","Grava exatamente LenB(texto) bytes, sem cabeçalho, BOM automático ou terminador interno.");
        method("ReadText","caminho As String, Optional codificacao As String = \"UTF-8\"","String","Decodifica texto UTF-8, ANSI ou UTF-16LE, retirando o BOM correspondente. Preserva quebras de linha.");
        method("WriteText","caminho As String, texto As String, Optional codificacao As String = \"UTF-8\", Optional sobrescrever As Boolean = False","Boolean","Codifica texto para o arquivo, sem adicionar BOM. Passe True para substituir o arquivo.");
        method("WriteType","caminho As String, valor As Type, Optional sobrescrever As Boolean = False","Boolean","Grava o layout binário do Type, incluindo o padding de Pack, sem cabeçalho.");
        method("ReadType","caminho As String, ByRef destino As Type","Boolean","Restaura todo o Type de tamanho correspondente após validar o arquivo.");
        method("WriteArray","caminho As String, valores(), Optional sobrescrever As Boolean = False","Boolean","Grava os elementos de largura fixa em sequência, sem descritor. Não aceita arrays String.");
        method("ReadArray","caminho As String, ByRef destino()","Boolean","Carrega um array de largura fixa. O tamanho deve corresponder ao fixo; um dinâmico é redimensionado conforme o arquivo.");
        method("Delete","caminho As String","Boolean","Apaga somente o arquivo do caminho absoluto exato.");
        method("MkDir","caminho As String, Optional intermediarias As Boolean = False","Boolean","Cria uma pasta. Com True, cria também as intermediárias.");
        method("RmDir","caminho As String","Boolean","Remove somente uma pasta vazia.");
        method("FileExists","caminho As String","Boolean","Verifica se há um arquivo no caminho absoluto.");
        method("DirExists","caminho As String","Boolean","Verifica se há uma pasta no caminho absoluto.");
    }else if(key=="registry"){
        auto method=[&](QString name,QString args,QString type,QString description){
            out.push_back({name,object+"."+name+"("+args+", Optional visao As Long = 0) As "+type,description,{},type,false});
        };
        const QString value="chave As String, nome As String";
        method("GetString",value+", Optional padrao As String = \"\"","String","Lê REG_SZ. Retorna o padrão se o valor não existir.");
        method("GetDword",value+", Optional padrao As Long = 0","Long","Lê REG_DWORD como Long de 0 a 4294967295. Retorna o padrão se o valor não existir.");
        method("GetOrCreateString",value+", padrao As String","String","Lê REG_SZ ou grava e retorna o padrão se ausente. Preserva um valor vazio existente.");
        method("GetOrCreateDword",value+", padrao As Long","Long","Lê REG_DWORD ou grava e retorna o padrão se ausente. Preserva zero existente.");
        method("SetString",value+", valor As String","Boolean","Grava REG_SZ e cria a chave se necessário.");
        method("SetDword",value+", valor As Long","Boolean","Grava REG_DWORD e cria a chave se necessário.");
        method("KeyExists","chave As String","Boolean","Verifica uma chave do Registro com caminho completo, iniciado por exemplo por HKCU.");
        method("ValueExists",value,"Boolean","Verifica a presença de um valor independentemente do tipo. Nome vazio indica o valor padrão.");
        method("DeleteValue",value,"Boolean","Remove um valor específico; retorna False se ausente.");
    }else if(key=="keyboard"){
        add("Connected","Boolean","Há ao menos um teclado listado pelo Raw Input do Windows. Somente leitura.");
        add("BlockedKeys","String","Resumo somente leitura das teclas físicas suprimidas do Windows (ex.: \"A,D,S,W\", \"*\" ou \"* (-Escape)\").");
        vjMethod("Block","teclas As String",{},"Suprime do Windows as teclas físicas informadas (ex.: \"W, A, S, D, Space\"). O ScriptPIE continua lendo essas teclas e suas saídas virtuais (Keyboard.X = True) não são bloqueadas. F12 nunca pode ser bloqueada.");
        vjMethod("Unblock","teclas As String",{},"Remove teclas da lista de bloqueio ou cria exceções quando BlockAll() estiver ativo.");
        vjMethod("BlockAll",{},{},"Suprime todas as teclas físicas do Windows (exceto F12 e exceções removidas por Unblock). Saídas do próprio ScriptPIE e Ctrl+Alt+F12 continuam funcionando.");
        vjMethod("UnblockAll",{},{},"Limpa toda a lista de bloqueio e libera todas as teclas físicas imediatamente.");
        vjMethod("IsBlocked","tecla As String","Boolean","Retorna True se a tecla física informada estiver bloqueada neste ciclo (F12 retorna sempre False).");
        QStringList names{"Space","Enter","Escape","Tab","Backspace","Left","Right","Up","Down","Insert","Delete","Home","End","PageUp","PageDown","LeftShift","RightShift","LeftCtrl","RightCtrl","LeftAlt","RightAlt","LeftWin","RightWin","Shift","Ctrl","Alt","CapsLock","NumLock","ScrollLock","PrintScreen","Pause","Minus","Equal","Comma","Period","Slash","Semicolon","Quote","LeftBracket","RightBracket","Backslash","Grave","NumpadAdd","NumpadSubtract","NumpadMultiply","NumpadDivide","NumpadDecimal"};
        for(char c='A';c<='Z';++c)names<<QString(QChar(c));
        for(int i=0;i<10;++i)names<<QString::number(i)<<"Numpad"+QString::number(i);
        for(int i=1;i<=24;++i)names<<"F"+QString::number(i);
        for(const auto& name:names)add(name,"Boolean",QStringList{"Shift","Ctrl","Alt"}.contains(name)?"Modificador agregado dos lados esquerdo e direito; somente leitura. Use Left/RightShift, Ctrl ou Alt para saídas específicas.":"Estado físico da tecla no snapshot. Atribuir publica uma saída virtual por ciclo; a última atribuição vence. Saídas não atribuídas são liberadas.");
    }else if(key=="mouse"){
        add("Connected","Boolean","Há ao menos um mouse listado pelo Raw Input do Windows. Somente leitura.");
        add("X","Double","Posição horizontal absoluta do cursor na tela principal, de -1 a +1 (0 = centro). Valores fora da faixa são limitados automaticamente.");
        add("Y","Double","Posição vertical absoluta do cursor na tela principal, de -1 a +1 (0 = centro). Valores fora da faixa são limitados automaticamente.");
        add("CursorPosX","Long","Posição horizontal absoluta do cursor em pixels na tela principal (0 a Largura-1). Valores fora da tela são limitados às bordas.");
        add("CursorPosY","Long","Posição vertical absoluta do cursor em pixels na tela principal (0 a Altura-1). Valores fora da tela são limitados às bordas.");
        add("DeltaX","Double","Deslocamento horizontal relativo por ciclo (positivo = direita). Na leitura, acumula o Raw Input físico; na escrita, injeta movimento relativo.");
        add("DeltaY","Double","Deslocamento vertical relativo por ciclo (positivo = baixo). Na leitura, acumula o Raw Input físico; na escrita, injeta movimento relativo.");
        add("Wheel","Double","Rolagem vertical no ciclo (+1 = um passo para cima). Aceita frações acumuladas entre ciclos.");
        add("WheelUp","Boolean","Leitura: True se houve rolagem física para cima no ciclo. Escrita: dispara 1 passo para cima na borda False -> True.");
        add("WheelDown","Boolean","Leitura: True se houve rolagem física para baixo no ciclo. Escrita: dispara 1 passo para baixo na borda False -> True.");
        for(const auto& name:QStringList{"LeftButton","RightButton","MiddleButton","Button4","Button5"})add(name,"Boolean","Estado físico do botão; atribuir publica saída virtual por ciclo.");
    }else if(key=="joystick"){
        add("Count","Long","Quantidade de controles físicos conectados (excluindo vJoy e Wiimote). Somente leitura.");
        add("Attached","Boolean","Indica se esta instância possui um alvo configurado (Attach/AttachById/AttachByPath). A instância padrão Joystick inicia vinculada ao índice 1.");
        add("Connected","Boolean","Indica se o controle físico vinculado está conectado neste ciclo. Somente leitura.");
        add("Index","Long","Índice atual (base 1) do controle vinculado na lista de dispositivos conectados, ou 0 se desconectado.");
        add("HasFFB","Boolean","Indica se o controle físico vinculado suporta Force Feedback no DirectInput. Somente leitura.");
        add("FFB","FfbOutput","Sub-objeto de saída Force Feedback (DirectInput) do controle físico.");
        add("Name","String","Nome do controle informado pelo SDL; vazio se desconectado.");
        add("VID","Long","Identificador de fabricante de 16 bits, ou zero se indisponível. Somente leitura.");
        add("PID","Long","Identificador de produto de 16 bits, ou zero se indisponível. Combine com VID para reconhecer o modelo.");
        add("Path","String","Caminho da interface HID informado pelo SDL; distingue coleções quando disponível.");
        add("SerialNumber","String","Número de série informado pelo SDL. Pode ser vazio.");
        add("LastError","String","Último diagnóstico de vínculo (Attach/AttachById/AttachByPath). Somente leitura.");
        add("AxisCount","Long","Quantidade de eixos do controle conectado.");
        add("ButtonCount","Long","Quantidade de botões do controle conectado.");
        for(const auto& name:QStringList{"X","Y","Z","Rx","Ry","Rz"})add(name,"Double","Eixo normalizado de -1 a +1; somente leitura. Retorna 0 quando desconectado.");
        add("POV","Long","Máscara SDL do primeiro hat: 0=centro, 1=cima, 2=direita, 4=baixo, 8=esquerda; diagonais combinam bits. Somente leitura.");
        for(int i=1;i<=99;++i)add("Axis"+QString::number(i),"Double","Eixo normalizado de -1 a +1, base 1; somente leitura.");
        for(int i=1;i<=128;++i)add("Button"+QString::number(i),"Boolean","Estado do botão físico, base 1; somente leitura. Compatível com Pressed, Released, PressCount, ReleaseCount, HeldTime e HeldDown.");
        vjMethod("DeviceName","Index As Long","String","Nome do controle conectado na posição base 1.");
        vjMethod("DeviceVID","Index As Long","Long","VID do controle conectado na posição base 1.");
        vjMethod("DevicePID","Index As Long","Long","PID do controle conectado na posição base 1.");
        vjMethod("DevicePath","Index As Long","String","Path HID do controle conectado na posição base 1.");
        vjMethod("DeviceSerial","Index As Long","String","Número de série do controle conectado na posição base 1.");
        vjMethod("DeviceHasFFB","Index As Long","Boolean","Indica se o controle na posição base 1 suporta FFB.");
        vjMethod("Attach","Index As Long","Boolean","Vincula a instância dinamicamente ao controle conectado na posição base 1 (independentemente de Path, VID ou PID).");
        vjMethod("AttachById","VID As Long, PID As Long, Optional Occurrence As Long = 1","Boolean","Vincula a instância ao controle correspondente a VID/PID (reconecta automaticamente quando o modelo retorna).");
        vjMethod("AttachByPath","Path As String","Boolean","Vincula a instância ao controle com o Path HID informado (reconecta automaticamente quando o caminho retorna).");
        vjMethod("Detach",{},{},"Desvincula a instância do controle físico e libera FFB associado.");
    }else if(key=="wiimote"){
        add("Count","Long","Quantidade de controles Wii Remote conectados (0..4). Somente leitura.");
        add("Attached","Boolean","Indica se a instância está vinculada a um slot. Somente leitura.");
        add("Index","Long","Slot físico vinculado (1..4), ou 0 quando desvinculado. Somente leitura.");
        add("Connected","Boolean","Indica se o controle Wii Remote deste slot completou o handshake e está respondendo. Somente leitura.");
        add("HasNunchuk","Boolean","Indica se há Nunchuk conectado (direto ou via passthrough do MotionPlus). Somente leitura.");
        add("HasMotionPlus","Boolean","Indica se há MotionPlus ativo em modo passthrough (0x05). Somente leitura.");
        add("Battery","Long","Nível bruto de bateria informado no relatório de status 0x20 (0..255). Somente leitura.");
        add("Status","Long","Flags brutas de status do relatório 0x20 (bit 1 = extensão, bit 3 = câmera IR ativa). Somente leitura.");
        add("LastError","Long","Último código de erro de leitura/escrita de memória (0 = sucesso). Somente leitura.");
        add("UniqueId","Long","CRC-16 da EEPROM 0x16E0 (0..65535) para o script identificar controles fisicamente. Somente leitura.");
        add("VID","Long","Vendor ID HID do dispositivo (0x057E). Somente leitura.");
        add("PID","Long","Product ID HID do dispositivo (0x0306 ou 0x0330). Somente leitura.");
        add("Path","String","Caminho da interface HID do Windows (ex: MI_00..MI_03 no DolphinBar). Somente leitura.");
        for(const auto& name:QStringList{"A","B","One","Two","Plus","Minus","Home","Up","Down","Left","Right"})
            add(name,"Boolean","Botão físico do Wiimote (compatível com Pressed, Released e HeldTime). Somente leitura.");
        for(const auto& name:QStringList{"AccelX","AccelY","AccelZ"})
            add(name,"Long","Acelerômetro bruto de 10 bits (0..1023). Use >> 2 para obter o byte superior de 8 bits. Somente leitura.");
        for(int i=1;i<=4;++i){
            add("Dot"+QString::number(i)+"Vis","Boolean","Indica se o ponto infravermelho "+QString::number(i)+" está visível (X < 1023 e Y < 1023). Somente leitura.");
            add("Dot"+QString::number(i)+"X","Long","Coordenada X bruta do ponto IR "+QString::number(i)+" (0..1023; 1023 quando invisível). Somente leitura.");
            add("Dot"+QString::number(i)+"Y","Long","Coordenada Y bruta do ponto IR "+QString::number(i)+" (0..767; 1023 quando invisível). Somente leitura.");
        }
        add("Rumble","Boolean","Ativa vibração enquanto atribuído True no ciclo. Parar ou omitir libera automaticamente.");
        for(int i=1;i<=4;++i)add("Led"+QString::number(i),"Boolean","Controla o LED "+QString::number(i)+" do Wiimote quando atribuído pelo script.");
        out.push_back({"Nunchuk",object+".Nunchuk","Subobjeto com os dados brutos da extensão Nunchuk (JoyX, JoyY, AccelX/Y/Z, C, Z).",{},{},false});
        out.push_back({"MotionPlus",object+".MotionPlus","Subobjeto com os dados brutos do giroscópio MotionPlus (Yaw, Roll, Pitch e flags Slow).",{},{},false});
        auto method=[&](QString name,QString args,QString type,QString description){
            out.push_back({name,object+"."+name+"("+args+")"+(type.isEmpty()?QString():" As "+type),description,{},type,false});
        };
        method("Attach","Slot As Long","Boolean","Vincula ao slot físico (1..4) e retorna True se estiver conectado agora.");
        method("Detach",{},{},"Desvincula a instância do slot físico.");
        method("DeviceConnected","Slot As Long","Boolean","Consulta se um slot físico está conectado sem alterar o vínculo.");
        method("SetIRSensitivity","nivel As Long",{},"Ajusta a sensibilidade da câmera IR (1..7, padrão 7). Valores fora da faixa geram erro 5.");
        method("ForceRestart",{},{},"Reinicia a máquina de estados e o handshake do slot mesmo se o controle parecer travado.");
        method("ReadEEPROM","endereco As Long, ByRef destino() As Byte, quantidade As Long, Optional offset As Long = 0","Long","Lê bytes da EEPROM interna do Wiimote (0x0000..0x16FF) em blocos de até 16 bytes. Retorna a quantidade lida.");
        method("WriteEEPROM","endereco As Long, origem() As Byte, quantidade As Long, Optional offset As Long = 0","Long","Grava bytes na EEPROM interna do Wiimote (0x0000..0x16FF). Retorna a quantidade gravada.");
        method("ReadRegister","endereco As Long, ByRef destino() As Byte, quantidade As Long, Optional offset As Long = 0","Long","Lê bytes do espaço de registradores do Wiimote (0x000000..0xFFFFFF, ex: 0xA40020 para calibração). Retorna a quantidade lida.");
        method("WriteRegister","endereco As Long, origem() As Byte, quantidade As Long, Optional offset As Long = 0","Long","Grava bytes no espaço de registradores do Wiimote (0x000000..0xFFFFFF). Retorna a quantidade gravada.");
    }else if(key=="wiimote.nunchuk"){
        add("JoyX","Long","Eixo X bruto do analógico do Nunchuk (0..255). Somente leitura.");
        add("JoyY","Long","Eixo Y bruto do analógico do Nunchuk (0..255). Somente leitura.");
        for(const auto& name:QStringList{"AccelX","AccelY","AccelZ"})
            add(name,"Long","Acelerômetro bruto de 10 bits do Nunchuk (0..1023). Somente leitura.");
        add("C","Boolean","Botão C do Nunchuk (compatível com Pressed, Released e HeldTime). Somente leitura.");
        add("Z","Boolean","Botão Z do Nunchuk (compatível com Pressed, Released e HeldTime). Somente leitura.");
    }else if(key=="wiimote.motionplus"){
        for(const auto& name:QStringList{"Yaw","Roll","Pitch"})
            add(name,"Long","Velocidade angular bruta de 14 bits do MotionPlus (0..16383). Somente leitura.");
        for(const auto& name:QStringList{"YawSlow","RollSlow","PitchSlow"})
            add(name,"Boolean","Indica modo de alta precisão (lento) do eixo correspondente no MotionPlus. Somente leitura.");
    }else if(key=="processes"){
        auto method=[&](QString name,QString args,QString type,QString description){
            out.push_back({name,object+"."+name+"("+args+") As "+type,description,{},type,false});
        };
        method("List","Optional Trecho As String = \"\"","Long()","Snapshot de PIDs. Filtra por trecho do nome sem distinguir maiúsculas/minúsculas. Trecho vazio lista todos os PIDs positivos.");
        method("Find","Trecho As String","Long","Primeiro PID do snapshot cujo nome contém o trecho, ou 0 se ausente.");
        const QString pid="Pid As Long";
        method("Exists",pid,"Boolean","True se o PID aparece no snapshot. Zero devolve False.");
        method("Name",pid,"String","Nome do executável no snapshot.");
        method("Path",pid,"String","Caminho completo do executável.");
        method("ParentPid",pid,"Long","PID do processo criador, mesmo se o pai tiver terminado.");
        method("ParentName",pid,"String","Nome do executável do pai. Vazio se não for possível confirmar sua identidade por ausência ou reutilização do PID.");
        method("ParentPath",pid,"String","Caminho completo do executável do pai. Vazio se o pai tiver terminado ou seu PID tiver sido reutilizado.");
        method("Threads",pid,"Long","Quantidade de threads no snapshot.");
        method("User",pid,"String","Conta do processo como DOMÍNIO\\Usuário; se não houver nome associado, devolve o SID.");
        method("CommandLine",pid,"String","Linha de comando do processo, com aspas e argumentos, quando o Windows autorizar a consulta.");
        method("Memory",pid+", Optional Tipo As Long = MemoryKind.Working","ULong","Memória em bytes: Working (residente total), Private (residente privada), Shared (residente compartilhável) ou Commit (privada comprometida).");
        method("CpuTimeMs",pid,"Double","Tempo de CPU acumulado em milissegundos (usuário + kernel).");
        method("CreatedAt",pid,"Date","Data e hora de criação em UTC.");
        method("SessionId",pid,"Long","ID da sessão Windows do processo.");
        method("SystemAffinity",{},"ULong","Máscara das CPUs lógicas ativas do sistema; requer um único grupo de processadores.");
        method("Kill","Pid As Long, Optional Codigo As Long = 1","Boolean","Solicita término forçado do PID indicado, sem esperar. False se já ausente ou encerrado.");
    }else if(key=="processaccess"){
        add("Observe","Long","Modo padrão de Process.Open para consultas e PointerSize.");
        add("Control","Long","Permissão para alterar afinidade e encerrar processo iniciado com Start. Combinável com Or.");
        add("MemoryRead","Long","Permissão para leitura de memória, módulos e resolução de ponteiros em Process.Memory. Combinável com Or.");
        add("MemoryWrite","Long","Permissão para escrita de memória em Process.Memory. Combinável com Or.");
    }else if(key=="memorykind"){
        add("Working","Long","Memória residente total; é o padrão de Processes.Memory.");
        add("Private","Long","Memória residente privada.");
        add("Shared","Long","Parte compartilhável da memória residente.");
        add("Commit","Long","Memória privada comprometida, residente ou não.");
    }else if(key=="process"){
        add("Executable","String","Caminho absoluto para o próximo Start.");
        add("Directory","String","Diretório de trabalho para Start. Vazio usa a pasta do executável.");
        add("LaunchAccess","Long","Flags ProcessAccess para o próximo Start (padrão: ProcessAccess.Control). Combinável com Or; não altera o vínculo atual.");
        add("Pid","Long","PID acompanhado, ou 0 se a instância está livre. Somente leitura.");
        add("Running","Boolean","True enquanto o processo acompanhado estiver ativo. Somente leitura.");
        add("Affinity","ULong","Máscara de CPU do processo vinculado. Alterar requer ProcessAccess.Control no Start ou no Open.");
        add("ExitCode","Long","Código de saída. Requer processo acompanhado e já terminado. Somente leitura.");
        for(const auto& branch:pie::ProcessBranches){
            const auto name=QString::fromLatin1(branch.name.data(),qsizetype(branch.name.size()));
            out.push_back({name,object+"."+name,"Ramo de inspeção e acesso à memória do processo vinculado.",{},{},false});
        }
        auto method=[&](QString name,QString args,QString type,QString description){
            out.push_back({name,object+"."+name+"("+args+") As "+type,description,{},type,false});
        };
        method("Start","Optional Argumentos() As String","Long","Abre Executable sem shell e devolve o PID sem esperar.");
        method("Open","Pid As Long, Optional Access As Long = ProcessAccess.Observe","Boolean","Acompanha um PID com as flags ProcessAccess desejadas (combináveis com Or). False se ausente; acesso recusado gera erro.");
        method("Close",{},"Boolean","Libera o acompanhamento sem encerrar o processo.");
        method("Kill",{},"Boolean","Solicita o término de um processo lançado com ProcessAccess.Control por esta instância, sem esperar.");
    }else if(key=="process.memory"){
        const auto name=pie::ProcessPointerSizeName;
        add(QString::fromLatin1(name.data(),qsizetype(name.size())),"Long","Largura em bytes dos ponteiros do processo vinculado ativo: 4 ou 8. Somente leitura.");
        auto method=[&](QString methodName,QString args,QString type,QString description){
            out.push_back({methodName,object+"."+methodName+"("+args+") As "+type,description,{},type,false});
        };
        const QString addr="Endereco As ULong";
        method("ModuleBase","Optional Nome As String = \"\"","ULong","Endereço base do módulo (case-insensitive) ou do executável principal quando omitido. Retorna 0 se ausente. Requer MemoryRead.");
        method("ModuleSize","Optional Nome As String = \"\"","ULong","Tamanho da imagem do módulo em bytes (ou 0 se ausente). Requer MemoryRead.");
        method("ResolvePointer","Base As ULong, Offsets() As Long","ULong","Resolve cadeia de ponteiros usando PointerSize (4 ou 8 bytes). Retorna 0 se algum ponteiro intermediário for nulo ou ilegível.");
        method("IsReadable",addr+", Tamanho As Long","Boolean","True se toda a faixa [Endereco, Endereco + Tamanho) estiver mapeada e legível no processo vinculado.");
        method("ReadByte",addr,"Byte","Lê 1 byte sem sinal da memória do processo. Requer MemoryRead.");
        method("ReadSByte",addr,"SByte","Lê 1 byte com sinal da memória do processo. Requer MemoryRead.");
        method("ReadShort",addr,"Short","Lê inteiro de 16 bits com sinal da memória do processo. Requer MemoryRead.");
        method("ReadUShort",addr,"UShort","Lê inteiro de 16 bits sem sinal da memória do processo. Requer MemoryRead.");
        method("ReadInteger",addr,"Integer","Lê inteiro de 32 bits com sinal da memória do processo. Requer MemoryRead.");
        method("ReadUInteger",addr,"UInteger","Lê inteiro de 32 bits sem sinal da memória do processo. Requer MemoryRead.");
        method("ReadLong",addr,"Long","Lê inteiro de 64 bits com sinal da memória do processo. Requer MemoryRead.");
        method("ReadULong",addr,"ULong","Lê inteiro de 64 bits sem sinal da memória do processo. Requer MemoryRead.");
        method("ReadFloat",addr,"Float","Lê Float IEEE-754 de 32 bits da memória do processo. Requer MemoryRead.");
        method("ReadDouble",addr,"Double","Lê Double IEEE-754 de 64 bits da memória do processo. Requer MemoryRead.");
        method("ReadString",addr+", MaxUnidades As Long, Optional Unicode As Boolean = False","String","Lê texto até o terminador NUL ou MaxUnidades (ANSI 8 bits por padrão; UTF-16LE 16 bits com Unicode = True). Requer MemoryRead.");
        method("ReadArray",addr+", ByRef Destino(), Optional Quantidade As Long","Boolean","Lê elementos contíguos para array de largura fixa. Retorna False se o endereço ou a leitura falhar.");
        method("ReadType",addr+", ByRef Destino","Boolean","Lê SizeOf(Destino) bytes para um Type gravável. Retorna False se o endereço ou a leitura falhar.");
        method("WriteByte",addr+", Valor As Byte","Boolean","Grava 1 byte sem sinal na memória do processo. Retorna False se falhar. Requer MemoryWrite.");
        method("WriteSByte",addr+", Valor As SByte","Boolean","Grava 1 byte com sinal na memória do processo. Retorna False se falhar. Requer MemoryWrite.");
        method("WriteShort",addr+", Valor As Short","Boolean","Grava inteiro de 16 bits com sinal na memória do processo. Retorna False se falhar. Requer MemoryWrite.");
        method("WriteUShort",addr+", Valor As UShort","Boolean","Grava inteiro de 16 bits sem sinal na memória do processo. Retorna False se falhar. Requer MemoryWrite.");
        method("WriteInteger",addr+", Valor As Integer","Boolean","Grava inteiro de 32 bits com sinal na memória do processo. Retorna False se falhar. Requer MemoryWrite.");
        method("WriteUInteger",addr+", Valor As UInteger","Boolean","Grava inteiro de 32 bits sem sinal na memória do processo. Retorna False se falhar. Requer MemoryWrite.");
        method("WriteLong",addr+", Valor As Long","Boolean","Grava inteiro de 64 bits com sinal na memória do processo. Retorna False se falhar. Requer MemoryWrite.");
        method("WriteULong",addr+", Valor As ULong","Boolean","Grava inteiro de 64 bits sem sinal na memória do processo. Retorna False se falhar. Requer MemoryWrite.");
        method("WriteFloat",addr+", Valor As Float","Boolean","Grava Float IEEE-754 de 32 bits na memória do processo. Retorna False se falhar. Requer MemoryWrite.");
        method("WriteDouble",addr+", Valor As Double","Boolean","Grava Double IEEE-754 de 64 bits na memória do processo. Retorna False se falhar. Requer MemoryWrite.");
        method("WriteArray",addr+", Origem(), Optional Quantidade As Long","Boolean","Grava elementos de um array contíguo na memória do processo. Retorna False se falhar. Requer MemoryWrite.");
        method("WriteType",addr+", Valor","Boolean","Grava SizeOf(Valor) bytes de um Type na memória do processo. Retorna False se falhar. Requer MemoryWrite.");
    }else if(key=="windows"){
        auto method=[&](QString name,QString args,QString type,QString description){
            out.push_back({name,object+"."+name+"("+args+") As "+type,description,{},type,false});
        };
        const QString pid="Optional Pid As Long = 0", hwnd="Optional Hwnd As Long";
        method("Active",{},"Long","Handle da janela ativa, ou 0 quando não houver.");
        method("List",pid,"Long()","Snapshot dos handles das janelas visíveis de nível superior. PID 0 lista todos os processos.");
        method("Find","Trecho As String, "+pid,"Long","Retorna o primeiro título que contém o trecho, sem distinguir maiúsculas/minúsculas. Sem correspondência retorna 0.");
        method("FindAll","Trecho As String, "+pid,"Long()","Retorna todas as janelas visíveis com o trecho no título. Trecho vazio não filtra por título.");
        method("Title",hwnd,"String","Título da janela indicada ou ativa. Um handle 0 explícito é inválido.");
        method("ProcessId",hwnd,"Long","PID da janela indicada ou ativa. Sem janela ativa retorna 0.");
        method("Exists","Hwnd As Long","Boolean","True se o handle ainda identifica uma janela. 0 retorna False.");
        const QString shape="X As Long, Y As Long, Largura As Long, Altura As Long";
        method("GetRect","ByRef X As Long, ByRef Y As Long, ByRef Largura As Long, ByRef Altura As Long, "+hwnd,"Boolean","Retângulo externo em coordenadas de tela. Sem janela ativa preserva os destinos e retorna False.");
        method("GetClientRect","ByRef X As Long, ByRef Y As Long, ByRef Largura As Long, ByRef Altura As Long, "+hwnd,"Boolean","Área cliente (sem moldura/título) em coordenadas de tela. Sem janela ativa preserva os destinos e retorna False.");
        method("GetMonitorRect","ByRef X As Long, ByRef Y As Long, ByRef Largura As Long, ByRef Altura As Long, "+hwnd,"Boolean","Retângulo completo do monitor da janela indicada ou do monitor principal quando omitida.");
        method("Activate","Hwnd As Long","Boolean","Pede primeiro plano. False se o Windows recusar.");
        method("Move","Hwnd As Long, "+shape,"Boolean","Solicita posição e tamanho sem tomar foco. X/Y podem ser negativos em outros monitores.");
        method("SetBorderless","Hwnd As Long, Ativo As Boolean","Boolean","Remove (True) ou restaura (False) bordas e barra de título (GWL_STYLE e GWL_EXSTYLE) com SWP_FRAMECHANGED.");
        method("SetTopMost","Hwnd As Long, Ativo As Boolean","Boolean","Alterna a janela entre HWND_TOPMOST (True) e HWND_NOTOPMOST (False) sem mover nem tomar foco.");
        method("GetStyle","Hwnd As Long","UInteger","Lê os bits de estilo Win32 (GWL_STYLE) da janela.");
        method("SetStyle","Hwnd As Long, Estilo As UInteger","Boolean","Grava os bits de GWL_STYLE e aplica SWP_FRAMECHANGED.");
        method("GetExStyle","Hwnd As Long","UInteger","Lê os bits de estilo estendido Win32 (GWL_EXSTYLE) da janela.");
        method("SetExStyle","Hwnd As Long, Estilo As UInteger","Boolean","Grava os bits de GWL_EXSTYLE e aplica SWP_FRAMECHANGED.");
        method("SetState","Hwnd As Long, Estado As Long","Boolean","Altera o estado da janela usando WindowState (Hide, Show, Minimize, Maximize ou Restore).");
        method("SetOpacity","Hwnd As Long, Alfa As Byte","Boolean","Define a opacidade da janela (0..255), aplicando WS_EX_LAYERED se necessário.");
    }else if(key=="windowstate"){
        add("Hide","Long","Oculta a janela (SW_HIDE).");
        add("Show","Long","Exibe a janela (SW_SHOW).");
        add("Minimize","Long","Minimiza a janela (SW_MINIMIZE).");
        add("Maximize","Long","Maximiza a janela (SW_MAXIMIZE).");
        add("Restore","Long","Restaura a janela (SW_RESTORE).");
    }else if(key=="gui"){
        auto method=[&](QString name,QString args,QString type,QString description){
            QString sig=object+"."+name+"("+args+")";if(!type.isEmpty())sig+=" As "+type;
            out.push_back({name,sig,description,{},type,false});
        };
        add("Title","String","Título da janela.");
        add("X","Long","Posição horizontal da janela em pixels.");
        add("Y","Long","Posição vertical da janela em pixels.");
        add("Width","Long","Largura da área cliente em pixels.");
        add("Height","Long","Altura da área cliente em pixels.");
        add("Visible","Boolean","Exibe ou oculta a janela.");
        add("Borderless","Boolean","Remove borda e barra de título (ideal para overlays e miras).");
        add("TopMost","Boolean","Mantém a janela sempre acima das outras.");
        add("NoActivate","Boolean","Exibe a janela sem roubar foco da aplicação ativa.");
        add("ClickThrough","Boolean","Permite que cliques do mouse atravessem a janela.");
        add("Resizable","Boolean","Permite redimensionar a janela quando não está em Borderless.");
        add("BackColor","UInteger","Cor de fundo 32 bits (0xAARRGGBB ou RGB(R, G, B)).");
        add("TransparentColor","UInteger","Cor chave transparente (color key) da janela; 0 desativa.");
        add("Opacity","Byte","Opacidade global da janela de 0 a 255.");
        add("Hwnd","Long","Handle nativo HWND da janela Win32 (0 antes da criação). Somente leitura.");
        add("Closed","Boolean","True durante todo o ciclo em que o usuário clicou no X da janela. Somente leitura.");
        add("Create","Gui.Create","Fábrica para criar controles tipados nesta janela (Label, Button, TextBox, CheckBox, Slider, Progress, Canvas, Frame, ComboBox, ListBox, Radio).");
        method("Position","X As Long, Y As Long, Width As Long, Height As Long",{},"Define posição e tamanho da janela de uma vez.");
        method("Move","X As Long, Y As Long",{},"Move a janela para (X, Y).");
        method("Size","Width As Long, Height As Long",{},"Altera largura e altura da janela.");
        method("Center",{},{},"Centraliza a janela na área útil do monitor.");
        method("Anchor","Quadrante As Long, Optional MargemX As Long = 0, Optional MargemY As Long = MargemX, Optional TelaCheia As Boolean = False",{},"Posiciona a janela em um dos 9 quadrantes GuiAnchor do monitor com margem opcional da borda.");
        method("Show",{},{},"Cria (se necessário) e exibe a janela.");
        method("Hide",{},{},"Oculta a janela sem destruir seus controles.");
        method("Close",{},{},"Fecha e destrói o HWND Win32 da janela.");
        method("Exists","Nome As String","Boolean","Indica se existe controle com esse nome (case-insensitive).");
        method("Remove","Nome As String","Boolean","Remove um controle da janela pelo nome.");
        method("Clear",{},{},"Remove todos os controles da janela.");
        method("Label","Chave As String | Long","GuiLabel","Obtém referência a um Label existente pelo nome ou índice.");
        method("Button","Chave As String | Long","GuiButton","Obtém referência a um Button existente pelo nome ou índice.");
        method("TextBox","Chave As String | Long","GuiTextBox","Obtém referência a um TextBox existente pelo nome ou índice.");
        method("CheckBox","Chave As String | Long","GuiCheckBox","Obtém referência a um CheckBox existente pelo nome ou índice.");
        method("Slider","Chave As String | Long","GuiSlider","Obtém referência a um Slider existente pelo nome ou índice.");
        method("Progress","Chave As String | Long","GuiProgress","Obtém referência a um Progress existente pelo nome ou índice.");
        method("Canvas","Chave As String | Long","GuiCanvas","Obtém referência a um Canvas existente pelo nome ou índice.");
        method("Frame","Chave As String | Long","GuiFrame","Obtém referência a um Frame visual existente pelo nome ou índice.");
        method("ComboBox","Chave As String | Long","GuiComboBox","Obtém referência a um ComboBox existente pelo nome ou índice.");
        method("ListBox","Chave As String | Long","GuiListBox","Obtém referência a um ListBox existente pelo nome ou índice.");
        method("Radio","Chave As String | Long","GuiRadio","Obtém referência a um Radio existente pelo nome ou índice.");
    }else if(key=="gui.create"){
        auto method=[&](QString name,QString type,QString description){
            out.push_back({name,object+"."+name+"(Chave As String | Long) As "+type,description,{},type,false});
        };
        method("Label","GuiLabel","Cria um Label (fundo transparente por padrão). Chave inteira gera Nome = \"Label\" & I.");
        method("Button","GuiButton","Cria um Button com eventos Clicked e Down. Chave inteira gera Nome = \"Button\" & I.");
        method("TextBox","GuiTextBox","Cria uma caixa de texto editável com evento Changed. Chave inteira gera Nome = \"TextBox\" & I.");
        method("CheckBox","GuiCheckBox","Cria uma caixa de seleção com Checked e Changed. Chave inteira gera Nome = \"CheckBox\" & I.");
        method("Slider","GuiSlider","Cria um controle deslizante com Value, Min, Max, Step e Changed.");
        method("Progress","GuiProgress","Cria uma barra de progresso com Value, Min e Max.");
        method("Canvas","GuiCanvas","Cria uma superfície 32 bits double-buffered sem flicker para gráficos e miras.");
        method("Frame","GuiFrame","Cria um quadro visual estilo VB6 (borda + título, sem agrupamento estrutural).");
        method("ComboBox","GuiComboBox","Cria uma lista suspensa com AddItem, SetItems, Clear, Count, SelectedIndex, SelectedText e Changed.");
        method("ListBox","GuiListBox","Cria uma lista rolável com AddItem, SetItems, Clear, Count, SelectedIndex, SelectedText e Changed.");
        method("Radio","GuiRadio","Cria um botão de opção com Caption, Checked, Changed e Group opcional.");
    }else if(key=="guialign"){
        add("Left","Long","Alinhamento à esquerda (0).");
        add("Center","Long","Alinhamento centralizado (1).");
        add("Right","Long","Alinhamento à direita (2).");
    }else if(key=="guianchor"){
        add("TopLeft","Long","Canto superior esquerdo (0).");
        add("TopCenter","Long","Topo centralizado (1).");
        add("TopRight","Long","Canto superior direito (2).");
        add("MiddleLeft","Long","Meio à esquerda (3).");
        add("Center","Long","Centro da tela (4).");
        add("MiddleRight","Long","Meio à direita (5).");
        add("BottomLeft","Long","Canto inferior esquerdo (6).");
        add("BottomCenter","Long","Base centralizada (7).");
        add("BottomRight","Long","Canto inferior direito (8).");
    }else if(key=="dialog"){
        auto method=[&](QString name,QString args,QString type,QString description){
            QString sig=object+"."+name+"("+args+")";if(!type.isEmpty())sig+=" As "+type;
            out.push_back({name,sig,description,{},type,false});
        };
        add("Running","Boolean","True enquanto houver um diálogo aberto. Somente leitura.");
        add("Done","Boolean","True durante todo o ciclo em que um diálogo assíncrono foi concluído (snapshot de 1 ciclo). Somente leitura.");
        add("Accepted","Boolean","True se o usuário confirmou o último diálogo (OK/Sim/Abrir/Salvar/Cor). Somente leitura.");
        add("Result","Long","Código DialogResult do último diálogo. Somente leitura.");
        add("Text","String","Texto ou caminho retornado pelo último diálogo (com máscara quando aplicável). Somente leitura.");
        add("RawText","String","Texto digitado sem os literais fixos da máscara. Somente leitura.");
        add("SelectedIndex","Long","Índice selecionado (base 0) na lista/combo da InputBox, ou -1. Somente leitura.");
        add("ColorValue","UInteger","Cor 32 bits (0xFFRRGGBB) retornada pelo último Dialog.Color. Somente leitura.");
        add("ItemCount","Long","Quantidade de itens cadastrados para a InputBox. Somente leitura.");
        add("InputMode","Long","Modo da InputBox (DialogInputMode.Text, Password, Combo, ComboList ou List). Persistente até Dialog.Reset().");
        add("Validation","Long","Validação exigida antes de liberar OK na InputBox (DialogValidation.None, Date ou Number). Persistente até Dialog.Reset().");
        add("AutoComplete","Boolean","Ativa autocompletar/filtro rápido na InputBox quando há itens (True por padrão).");
        add("Mask","String","Máscara padrão da InputBox (ex.: \"99/99/9999\", \"999.999.999-99\" ou \"DATA;99/99/9999\").");
        method("Message","Texto As String, Optional Titulo As String = \"ScriptPIE\", Optional Botoes As Long = DialogButtons.Ok, Optional Icone As Long = DialogIcon.None","Long","Exibe uma caixa de mensagem bloqueante cooperativa (cancelável por Stop/F12) e devolve DialogResult.");
        method("OpenFile","Optional Titulo As String, Optional Filtro As String, Optional PastaInicial As String","String","Abre o seletor de arquivo do Windows (bloqueante cooperativo). Devolve \"\" se cancelar.");
        method("SaveFile","Optional Titulo As String, Optional Filtro As String, Optional NomeInicial As String","String","Abre o diálogo Salvar Como do Windows (bloqueante cooperativo). Devolve \"\" se cancelar.");
        method("SelectFolder","Optional Titulo As String, Optional PastaInicial As String","String","Abre o seletor de pasta do Windows (bloqueante cooperativo). Devolve \"\" se cancelar.");
        method("Color","Optional CorInicial As UInteger = 0xFFFFFFFF","UInteger","Abre o seletor de cor do Windows (bloqueante cooperativo) e devolve 0xFFRRGGBB.");
        method("Input","Prompt As String, Optional Titulo As String = \"Entrada\", Optional Padrao As String = \"\", Optional Mascara As String = \"\"","String","Abre a InputBox (com suporte a máscara, validação Data/Número, ComboBox, Lista e autocompletar). Devolve \"\" se cancelar.");
        method("StartMessage","Texto As String, Optional Titulo As String, Optional Botoes As Long, Optional Icone As Long","Boolean","Abre Message de forma assíncrona sem travar o Loop; acompanhe por Dialog.Done.");
        method("StartOpenFile","Optional Titulo As String, Optional Filtro As String, Optional PastaInicial As String","Boolean","Abre OpenFile de forma assíncrona sem travar o Loop; acompanhe por Dialog.Done.");
        method("StartSaveFile","Optional Titulo As String, Optional Filtro As String, Optional NomeInicial As String","Boolean","Abre SaveFile de forma assíncrona sem travar o Loop; acompanhe por Dialog.Done.");
        method("StartSelectFolder","Optional Titulo As String, Optional PastaInicial As String","Boolean","Abre SelectFolder de forma assíncrona sem travar o Loop; acompanhe por Dialog.Done.");
        method("StartColor","Optional CorInicial As UInteger = 0xFFFFFFFF","Boolean","Abre o seletor de cor de forma assíncrona sem travar o Loop; acompanhe por Dialog.Done e Dialog.ColorValue.");
        method("StartInput","Prompt As String, Optional Titulo As String, Optional Padrao As String, Optional Mascara As String","Boolean","Abre a InputBox de forma assíncrona sem travar o Loop; acompanhe por Dialog.Done.");
        method("Cancel",{},{},"Fecha imediatamente um diálogo em aberto.");
        method("Reset",{},{},"Volta InputMode, Validation, AutoComplete, Mask e Items para o padrão inicial.");
        method("ClearItems",{},{},"Limpa a lista de itens da InputBox.");
        method("AddItem","Item As String",{},"Adiciona um item à lista/combo da InputBox.");
        method("SetItems","Itens As String | String()",{},"Substitui os itens da InputBox a partir de um array String() ou de texto separado por '|'.");
    }else if(key=="dialogbuttons"){
        add("Ok","Long","Apenas botão OK (0).");
        add("OkCancel","Long","Botões OK e Cancelar (1).");
        add("YesNo","Long","Botões Sim e Não (2).");
        add("YesNoCancel","Long","Botões Sim, Não e Cancelar (3).");
        add("RetryCancel","Long","Botões Repetir e Cancelar (4).");
    }else if(key=="dialogicon"){
        add("None","Long","Sem ícone (0).");
        add("Info","Long","Ícone de informação (1).");
        add("Question","Long","Ícone de pergunta (2).");
        add("Warning","Long","Ícone de aviso (3).");
        add("Error","Long","Ícone de erro (4).");
    }else if(key=="dialogresult"){
        add("None","Long","Nenhum resultado (0).");
        add("Ok","Long","Botão OK (1).");
        add("Cancel","Long","Botão Cancelar ou fechamento (2).");
        add("Yes","Long","Botão Sim (3).");
        add("No","Long","Botão Não (4).");
        add("Retry","Long","Botão Repetir (5).");
    }else if(key=="dialoginputmode"){
        add("Text","Long","Campo de texto simples (0).");
        add("Password","Long","Campo de senha mascarado (1).");
        add("Combo","Long","ComboBox editável com autocompletar (2).");
        add("ComboList","Long","ComboBox restrito aos itens da lista (3).");
        add("List","Long","ListBox com filtro rápido e duplo clique (4).");
    }else if(key=="dialogvalidation"){
        add("None","Long","Sem validação extra além da máscara (0).");
        add("Date","Long","Exige data gregoriana válida; usa 99/99/9999 se Mask estiver vazia (1).");
        add("Number","Long","Exige número inteiro ou decimal válido (2).");
    }else if(key=="guilabel"||key=="guibutton"||key=="guitextbox"||key=="guicheckbox"||key=="guislider"||key=="guiprogress"||key=="guicanvas"||key=="guiframe"||key=="guicombobox"||key=="guilistbox"||key=="guiradio"){
        auto method=[&](QString name,QString args,QString description){
            out.push_back({name,object+"."+name+"("+args+")",description,{},{},false});
        };
        auto methodRet=[&](QString name,QString args,QString type,QString description){
            out.push_back({name,object+"."+name+"("+args+") As "+type,description,{},type,false});
        };
        add("Name","String","Nome canônico do controle. Somente leitura.");
        add("X","Long","Posição horizontal relativa à janela em pixels.");
        add("Y","Long","Posição vertical relativa à janela em pixels.");
        add("Width","Long","Largura do controle em pixels.");
        add("Height","Long","Altura do controle em pixels.");
        add("Visible","Boolean","Exibe ou oculta o controle.");
        add("Enabled","Boolean","Habilita ou desabilita a interação com o controle.");
        add("BackColor","UInteger","Cor de fundo 32 bits (0 = transparente em Label).");
        add("ForeColor","UInteger","Cor do texto 32 bits.");
        add("FontName","String","Nome da fonte do controle.");
        add("FontSize","Long","Tamanho da fonte em pontos.");
        add("Bold","Boolean","Ativa negrito na fonte.");
        add("Italic","Boolean","Ativa itálico na fonte.");
        add("Tooltip","String","Dica exibida ao passar o mouse sobre o controle.");
        add("Focused","Boolean","True quando este controle possui o foco de teclado no snapshot do ciclo. Somente leitura.");
        add("Hover","Boolean","True enquanto o ponteiro do mouse estiver sobre este controle. Somente leitura.");
        method("Position","X As Long, Y As Long, Width As Long, Height As Long","Define posição e tamanho do controle.");
        method("Move","X As Long, Y As Long","Move o controle para (X, Y).");
        method("Size","Width As Long, Height As Long","Redimensiona o controle para (Width, Height).");
        method("Focus",{},"Move o foco de teclado para este controle.");
        if(key=="guilabel"){
            add("Caption","String","Texto exibido pelo Label.");
            add("Align","Long","Alinhamento horizontal (GuiAlign.Left, Center ou Right).");
        }else if(key=="guibutton"){
            add("Caption","String","Rótulo do botão.");
            add("Clicked","Boolean","True durante todo o ciclo em que o botão foi clicado. Somente leitura.");
            add("Down","Boolean","True enquanto o botão estiver pressionado. Somente leitura.");
        }else if(key=="guitextbox"){
            add("Text","String","Texto atual da caixa de entrada.");
            add("Changed","Boolean","True durante todo o ciclo em que o usuário alterou o texto. Somente leitura.");
            add("ReadOnly","Boolean","Impede edição manual mantendo seleção e cópia.");
            add("MultiLine","Boolean","Permite múltiplas linhas com rolagem vertical.");
            add("Password","Boolean","Mascara os caracteres digitados como senha (modo linha única).");
            add("MaxLength","Long","Limite máximo de caracteres (0 = padrão Win32).");
            method("AppendLine","Texto As String","Anexa uma nova linha ao texto e rola automaticamente até o final.");
            method("Clear",{},"Limpa o conteúdo do TextBox.");
        }else if(key=="guicheckbox"){
            add("Caption","String","Texto ao lado da caixa de seleção.");
            add("Checked","Boolean","Estado marcado/desmarcado do CheckBox.");
            add("Changed","Boolean","True durante todo o ciclo em que o usuário alternou Checked. Somente leitura.");
        }else if(key=="guislider"){
            add("Value","Long","Valor atual do controle deslizante.");
            add("Min","Long","Valor mínimo do intervalo.");
            add("Max","Long","Valor máximo do intervalo.");
            add("Step","Long","Passo de incremento por tecla/seta.");
            add("Changed","Boolean","True durante todo o ciclo em que o usuário moveu o Slider. Somente leitura.");
        }else if(key=="guiprogress"){
            add("Value","Long","Valor atual da barra de progresso.");
            add("Min","Long","Valor mínimo da barra.");
            add("Max","Long","Valor máximo da barra.");
        }else if(key=="guiframe"){
            add("Caption","String","Título exibido na borda superior do Frame.");
        }else if(key=="guicombobox"||key=="guilistbox"){
            add("Count","Long","Quantidade total de itens. Somente leitura.");
            add("SelectedIndex","Long","Índice selecionado (base 0) ou -1 quando nenhum item está selecionado.");
            add("SelectedText","String","Texto do item selecionado ou \"\" quando SelectedIndex = -1. Somente leitura.");
            add("Changed","Boolean","True durante todo o ciclo em que o usuário alterou a seleção. Somente leitura.");
            method("AddItem","Texto As String","Adiciona um item ao final da lista.");
            method("SetItems","Itens As String | String()","Substitui os itens a partir de String separada por '|' ou array String().");
            methodRet("RemoveItem","Indice As Long","Boolean","Remove o item no índice base 0 informado e retorna True se existia.");
            method("Clear",{},"Remove todos os itens e define SelectedIndex = -1.");
            methodRet("Item","Indice As Long","String","Retorna o texto do item no índice base 0 informado.");
        }else if(key=="guiradio"){
            add("Caption","String","Texto exibido ao lado do botão de opção.");
            add("Checked","Boolean","Indica se esta opção está selecionada (desmarca automaticamente os demais Radios do mesmo Group).");
            add("Changed","Boolean","True durante todo o ciclo em que o usuário selecionou esta opção. Somente leitura.");
            add("Group","String","Nome do grupo de exclusividade mútua (padrão vazio agrupa entre si).");
        }else if(key=="guicanvas"){
            add("MouseX","Long","Coordenada X do mouse sobre o Canvas em pixels (-1 antes da primeira entrada). Somente leitura.");
            add("MouseY","Long","Coordenada Y do mouse sobre o Canvas em pixels (-1 antes da primeira entrada). Somente leitura.");
            add("MouseOver","Boolean","True enquanto o ponteiro estiver sobre o Canvas. Somente leitura.");
            add("MouseDown","Boolean","True enquanto o botão esquerdo estiver pressionado sobre o Canvas. Somente leitura.");
            add("MouseClicked","Boolean","True durante todo o ciclo em que houve clique esquerdo no Canvas. Somente leitura.");
            add("MouseRightClicked","Boolean","True durante todo o ciclo em que houve clique direito no Canvas. Somente leitura.");
            method("Clear","Optional Cor As UInteger = BackColor","Preenche o back-buffer inteiro com a cor informada.");
            method("Pixel","X As Long, Y As Long, Cor As UInteger","Desenha um pixel (com mistura alfa se A < 255).");
            method("Line","X1 As Long, Y1 As Long, X2 As Long, Y2 As Long, Cor As UInteger, Optional Espessura As Long = 1","Desenha uma linha no back-buffer.");
            method("Rect","X As Long, Y As Long, Width As Long, Height As Long, Cor As UInteger, Optional Preenchido As Boolean = False","Desenha contorno ou retângulo preenchido.");
            method("Circle","CX As Long, CY As Long, Raio As Long, Cor As UInteger, Optional Preenchido As Boolean = False","Desenha circunferência ou disco preenchido.");
            method("Text","X As Long, Y As Long, Texto As String, Cor As UInteger, Optional Tamanho As Long = 10","Renderiza texto direto no back-buffer do Canvas.");
            methodRet("DrawImage","X As Long, Y As Long, Arquivo As String, Optional Largura As Long = 0, Optional Altura As Long = 0","Boolean","Carrega e desenha PNG/BMP com canal alpha no back-buffer (com cache em memória).");
            method("Scroll","DX As Long, DY As Long, Optional CorFundo As UInteger = BackColor","Desloca o conteúdo do back-buffer (ideal para gráficos de sensores em tempo real).");
            method("Present",{},"Publica o back-buffer no front-buffer e atualiza a tela em um único blit sem flicker.");
        }
    }else if(key=="controls"){
        auto method=[&](QString name,QString args,QString type,QString description){
            out.push_back({name,object+"."+name+"("+args+") As "+type,description,{},type,false});
        };
        const QString hwnd="Hwnd As Long";
        method("List","Janela As Long","Long()","Lista os handles dos controles descendentes, inclusive ocultos e aninhados.");
        method("FindById","Janela As Long, Id As Long","Long","Procura um descendente pelo ID Win32. Retorna 0 se ausente; IDs duplicados geram erro 5.");
        method("Id",hwnd,"Long","Retorna o ID Win32 do controle.");
        method("ClassName",hwnd,"String","Retorna a classe Win32 do controle.");
        method("GetText",hwnd,"String","Lê o texto de um controle compatível. Prazo excedido ou acesso recusado gera erro 57.");
        method("SetText",hwnd+", Texto As String","Boolean","Altera o texto de um controle compatível de outro processo. Retorna False se a operação não for confirmada.");
        method("Click",hwnd,"Boolean","Envia um clique a um botão Win32 de outro processo sem mover o cursor. True confirma a entrega da mensagem.");
    }else if(key=="clipboard"){
        auto method=[&](QString name,QString args,QString type,QString description){
            out.push_back({name,object+"."+name+"("+args+") As "+type,description,{},type,false});
        };
        method("GetFormat","Formato As Long","Boolean","Verifica um formato. vbCFText aceita texto Unicode e ANSI; vbCFRTF consulta Rich Text Format.");
        method("SetText","Texto As String","Boolean","Substitui a área de transferência por texto Unicode. String vazia continua sendo texto; NUL interno gera erro.");
        method("GetText",{},"String","Lê o texto. Sem texto, retorna String vazia. GetFormat distingue texto vazio de ausência.");
        method("SavePicture","Arquivo As String","Boolean","Salva um bitmap da área de transferência como BMP ou PNG em caminho absoluto. False se não houver bitmap.");
        method("Clear",{},"Boolean","Remove todos os dados da área de transferência.");
    }else if(key=="udp"){
        add("Listener","Boolean","True abre o socket e enfileira datagramas. False fecha a escuta e esvazia a fila. O envio funciona também com Listener desligado.");
        add("LocalAddress","String","Endereço IPv4 local. 0.0.0.0 representa todas as interfaces. Configure antes de ligar Listener.");
        add("LocalPort","Long","Porta local; 0 deixa o sistema escolher. Configure antes de ligar Listener.");
        add("BoundPort","Long","Porta do listener. Zero quando desligado; somente leitura.");
        add("TargetAddress","String","IPv4 numérico de destino de Send e SendText.");
        add("TargetPort","Long","Porta de destino de Send e SendText.");
        add("Broadcast","Boolean","Habilita envio para broadcast IPv4, usando o destino explícito.");
        add("Encoding","String","UTF-8, ANSI (CP1252) ou UTF-16LE. Só afeta os métodos de texto.");
        add("LastSenderAddress","String","Endereço de origem do último datagrama lido com sucesso.");
        add("LastSenderPort","Long","Porta de origem do último datagrama lido com sucesso.");
        add("LastSize","Long","Tamanho do último datagrama lido, em bytes.");
        add("Dropped","Long","Datagramas descartados por lotação da fila local; não mede perdas da rede.");
        auto method=[&](QString name,QString args,QString type,QString description){
            out.push_back({name,object+"."+name+"("+args+") As "+type,description,{},type,false});
        };
        method("Available",{},"Long","Quantidade de datagramas na fila. Não remove dados.");
        method("Send","Dados","Boolean","Envia um datagrama de layout binário fixo para TargetAddress e TargetPort.");
        method("Receive","ByRef Destino","Boolean","Lê o datagrama mais antigo sem esperar. Valida o tamanho/layout antes de alterar o destino.");
        method("SendText","Texto As String","Boolean","Codifica um datagrama de texto e envia ao destino configurado.");
        method("ReceiveText","ByRef Texto As String","Boolean","Lê e decodifica um datagrama sem esperar. False para fila vazia; um datagrama vazio é válido.");
    }else if(key=="worker"){
        add("Cancelled","Boolean","True após um pedido de cancelamento da tarefa corrente. Só leitura.");
        out.push_back({"Receive",object+".Receive(ByRef Texto As String [, TimeoutMs As Long = 0]) As Boolean","Lê ou espera a próxima mensagem. False preserva Texto; cancelar acorda a espera.",{},"Boolean",false});
        out.push_back({"Reply",object+".Reply(Texto As String) As Boolean","Envia uma resposta ao Loop Principal sem esperar. False se a fila estiver cheia.",{},"Boolean",false});
    }else if(key=="thread"){
        add("Value","Long","Parâmetro inicial da função, copiado em Start. Alterá-lo não modifica a execução atual.");
        add("Status","String","Idle, Running, Pausing, Paused, Cancelling, Stopping, Stopped, Completed ou Failed. Somente leitura.");
        add("LastReturn","Long","Resultado da função quando Status é Completed. Zero em uma execução nova ou sem resultado.");
        add("Error","String","Mensagem de erro da última falha; vazia antes de uma falha. Somente leitura.");
        auto method=[&](QString name,QString args,QString type,QString description){
            out.push_back({name,object+"."+name+"("+args+")"+(type.isEmpty()?QString():" As "+type),description,{},type,false});
        };
        out.push_back({"Execute",object+".Execute = AddressOf Rotina","Function Rotina(ByVal X As Long) As Long. Atribua Nothing para limpar a configuração da próxima execução.",{},"AddressOf",false});
        method("Start",{},{},"Inicia com a configuração atual. Se ainda estiver ativa, não inicia outra execução.");
        method("Pause",{},{},"Solicita uma pausa no próximo ponto seguro; aguarde Status = Paused sem bloquear o Loop.");
        method("Resume",{},{},"Continua a mesma execução, sem descartar mensagens ou variáveis.");
        method("Stop",{},{},"Solicita parada no próximo ponto seguro, sem resultado. Acorda a instância pausada.");
        method("Cancel",{},{},"Solicita encerramento cooperativo. A função pode consultar Worker.Cancelled, fazer limpeza e retornar um resultado.");
        method("Post","Texto As String","Boolean","Enfileira uma cópia da mensagem. False quando a fila está cheia ou a execução não aceita mensagens.");
        method("Poll","ByRef Texto As String","Boolean","Retira a próxima resposta sem esperar. False preserva Texto.");
    }else if(key=="timer"){
        add("Interval","Long","Intervalo em milissegundos. Zero ou negativo desabilita os disparos, mas ainda permite medir o tempo.");
        add("Count","Long","Número de disparos desde Start ou Reset, inclusive sem callback. Somente leitura.");
        add("Elapsed","Double","Milissegundos desde Start ou Reset; congela em Stop. Somente leitura.");
        add("Id","Long","Identificador entregue ao callback. Zero na instância padrão. Somente leitura.");
        add("Running","Boolean","True enquanto a contagem estiver ativa. Somente leitura.");
        add("LastReturn","Long","Último valor devolvido pelo callback. O Loop pode lê-lo no ciclo seguinte; Start e Reset zeram o valor. Somente leitura.");
        out.push_back({"Execute",object+".Execute = AddressOf Rotina","Function Rotina(ByVal Id As Long) As Long. Retorne vbTimerCancel (-1) para parar o Timer. Atribua Nothing para retirar o callback, sem alterar os contadores.",{},"AddressOf",false});
        out.push_back({"Start",object+".Start()","Inicia uma nova contagem, zerando Elapsed, Count e LastReturn.",{},{},false});
        out.push_back({"Reset",object+".Reset()","Zera Elapsed, Count e LastReturn e recomeça, mesmo se parado.",{},{},false});
        out.push_back({"Stop",object+".Stop()","Suspende os disparos e congela os contadores.",{},{},false});
    }else if(key=="serial"){
        add("Port","String","Nome da porta COM (ex: COM8 ou \\\\.\\COM12). Configurável antes de Open.");
        add("Baud","Long","Taxa em bps de 1 a 4000000 (padrão 9600). Configurável antes de Open.");
        add("DataBits","Long","Bits de dados de 5 a 8 (padrão 8). Configurável antes de Open.");
        add("Parity","String","Paridade: None (padrão), Odd, Even, Mark ou Space. Configurável antes de Open.");
        add("StopBits","Double","Bits de parada: 1 (padrão), 1.5 (requer 5 bits) ou 2 (requer 6..8 bits). Configurável antes de Open.");
        add("FlowControl","String","Controle de fluxo: None (padrão), RTSCTS ou XONXOFF. Configurável antes de Open.");
        add("Dtr","Boolean","Linha DTR (padrão True). Alterar com a porta aberta atua imediatamente no hardware.");
        add("Rts","Boolean","Linha RTS (padrão True). Com a porta aberta atua imediatamente; rejeitado em modo RTSCTS.");
        add("IsOpen","Boolean","Indica se esta instância possui uma porta aberta. Somente leitura.");
        add("Connected","Boolean","Sessão aberta e sem falha detectada; não representa DSR/CTS nem prova de interlocutor RS232. Somente leitura.");
        add("Error","Long","Código Win32 da primeira falha assíncrona, ou zero. Disponível até Close; não altera Err.LastDllError. Somente leitura.");
        add("Available","Long","Quantidade de bytes já coletados na fila RX. Consulta viva, não congelada por ciclo. Somente leitura.");
        add("Pending","Long","Bytes da fila TX de software ainda não confirmados ao driver. Somente leitura.");
        auto method=[&](QString name,QString args,QString type,QString description){
            out.push_back({name,object+"."+name+"("+args+")"+(type.isEmpty()?QString():" As "+type),description,{},type,false});
        };
        method("Open","Optional porta As String, Optional baud As Long",{},"Abre a porta COM exclusivamente com as propriedades configuradas (porta e baud opcionais sobrescrevem Port e Baud antes de abrir). Limite de 16 portas simultâneas.");
        method("Close",{},{},"Cancela I/O pendente e fecha a porta. Idempotente quando já está fechada. Stop/erro também fecha automaticamente.");
        method("Read","ByRef destino() As Byte, Optional quantidade As Long = -1, Optional offset As Long = 0","Long","Consome bytes já disponíveis sem esperar; retorna a quantidade efetiva ou zero. Aceita arrays Byte e campos Byte de Type. Porta fechada gera erro 52.");
        method("Write","origem() As Byte | origem As String, Optional quantidade As Long = -1, Optional offset As Long = 0","Long","Enfileira bytes sem esperar transmissão física; retorna quantidade aceita (possivelmente parcial/zero). String envia bytes exatos de Option String Code. Porta fechada gera erro 52.");
        method("ReadText","Optional maxBytes As Long = -1","String","Atalho para ler bytes disponíveis na fila RX como String na codificação do projeto (ANSI 8 bits ou UTF-16LE par em Unicode). Retorna vazio se não houver dados; porta fechada gera erro 52.");
        method("Ports",{},"String()","Atualiza o snapshot de portas COM do Windows ordenado por número e retorna um array String() com os nomes (ex: COM8). Não abre portas.");
        method("PortDescription","porta As String","String","Descrição amigável da porta no snapshot de enumeração (consulta sem distinção de caixa; retorna vazio se ausente).");
        method("PortId","porta As String","String","Identidade PnP da porta no snapshot de enumeração (consulta sem distinção de caixa; retorna vazio se ausente).");
    }else if(key=="hid"){
        add("Path","String","Caminho completo da coleção HID no Windows. Configurável antes de Open.");
        add("Access","String","Modo de acesso da próxima abertura: ReadWrite (padrão), Read, Write ou Metadata. Configurável antes de Open.");
        add("QueueReports","Long","Capacidade das filas RX/TX em número de relatórios de 1 a 4096 (padrão 64). Configurável antes de Open.");
        add("IsOpen","Boolean","Indica se esta instância possui uma conexão HID aberta. Somente leitura.");
        add("Connected","Boolean","Conexão aberta sem falha detectada; não representa presença física instantânea sem leitura pendente. Somente leitura.");
        add("Error","Long","Primeiro código Win32 de falha de transporte assíncrona ou Feature, ou zero. Não altera Err.LastDllError. Somente leitura.");
        add("Available","Long","Número de Input Reports inteiros disponíveis na fila RX (0 quando fechada). Consulta viva. Somente leitura.");
        add("Pending","Long","Número de Output Reports pendentes na fila TX (0 quando fechada). Somente leitura.");
        add("InputReportLength","Long","Tamanho máximo em bytes do Input Report descoberto na abertura, incluindo o byte 0 de Report ID (0 se ausente/fechada). Somente leitura.");
        add("OutputReportLength","Long","Tamanho máximo em bytes do Output Report descoberto na abertura, incluindo o byte 0 de Report ID (0 se ausente/fechada). Somente leitura.");
        add("FeatureReportLength","Long","Tamanho máximo em bytes do Feature Report descoberto na abertura, incluindo o byte 0 de Report ID (0 se ausente/fechada). Somente leitura.");
        auto method=[&](QString name,QString args,QString type,QString description){
            out.push_back({name,object+"."+name+"("+args+")"+(type.isEmpty()?QString():" As "+type),description,{},type,false});
        };
        method("Open","Optional caminho As String, Optional acesso As String = \"ReadWrite\", Optional filaRelatorios As Long = 64",{},"Abre a coleção HID e descobre os tamanhos de Input/Output/Feature Reports (argumentos opcionais sobrescrevem Path, Access e QueueReports antes de abrir). Limite de 16 conexões simultâneas.");
        method("Close",{},{},"Cancela I/O pendente e fecha a conexão. Idempotente quando já está fechada. Stop/erro também fecha automaticamente.");
        method("Read","ByRef destino() As Byte, Optional offset As Long = 0","Long","Consome um Input Report inteiro já coletado ou retorna zero sem esperar. Offset em bytes desde LBound; conexão fechada gera erro 52.");
        method("Write","origem() As Byte, Optional offset As Long = 0","Long","Enfileira um Output Report inteiro do tamanho descoberto ou retorna zero se a fila está cheia. Preserva o Report ID no primeiro byte; conexão fechada gera erro 52.");
        method("GetFeature","ByRef destino() As Byte, Optional offset As Long = 0","Long","Consulta síncrona de Feature Report pelo canal de controle. O primeiro byte seleciona o Report ID (inclusive zero). Requer acesso Read/ReadWrite; conexão fechada gera erro 52.");
        method("SetFeature","origem() As Byte, Optional offset As Long = 0","Long","Envia sincronicamente um Feature Report pelo canal de controle. Usa exatamente FeatureReportLength bytes desde offset, incluindo Report ID. Requer acesso Write/ReadWrite; conexão fechada gera erro 52.");
        method("Devices","Optional VID As Long = -1, Optional PID As Long = -1","String()","Atualiza o snapshot de coleções HID presentes filtradas por VID/PID (0..65535 ou -1) e retorna um array String() com os caminhos ordenados.");
        method("Name","caminho As String","String","Nome do produto ou descrição amigável da coleção no snapshot HID (vazio se ausente).");
        method("Manufacturer","caminho As String","String","String de fabricante da coleção no snapshot HID (vazio se ausente).");
        method("SerialNumber","caminho As String","String","Número de série fornecido pelo dispositivo no snapshot HID (vazio se ausente).");
        method("VID","caminho As String","Long","Vendor ID (0..65535) da coleção no snapshot HID, ou -1 se indisponível/ausente.");
        method("PID","caminho As String","Long","Product ID (0..65535) da coleção no snapshot HID, ou -1 se indisponível/ausente.");
        method("UsagePage","caminho As String","Long","Usage Page HID (0..65535) da coleção no snapshot, ou -1 se indisponível/ausente.");
        method("Usage","caminho As String","Long","Usage HID (0..65535) da coleção no snapshot, ou -1 se indisponível/ausente.");
    }else if(key=="json"){
        auto method=[&](QString name,QString args,QString type,QString description){
            out.push_back({name,object+"."+name+"("+args+") As "+type,description,{},type,false});
        };
        const QString keyArg="Chave As String";
        method("Parse","Texto As String","Boolean","Lê um documento JSON. Se for inválido, gera erro e preserva o documento anterior.");
        method("Stringify","Optional Indentado As Boolean = False","String","Devolve o documento completo; True faz a formatação com recuo.");
        method("Clear",{},"Boolean","Troca o documento por um objeto vazio.");
        method("Has",keyArg,"Boolean","Verifica se a chave exata existe no objeto raiz, inclusive se o valor for null.");
        method("IsNull",keyArg,"Boolean","Testa se o valor de uma chave existente é null.");
        method("SetNull",keyArg,"Boolean","Insere ou atualiza uma chave do objeto raiz com null.");
        method("Remove",keyArg,"Boolean","Remove a chave e retorna False se ela não existir.");
        const QString path="Caminho As String", optionalPath="Optional Caminho As String = \"\"";
        method("HasAt",path,"Boolean","Testa a existência do nó pelo JSON Pointer. Use / para separar segmentos e índices de array base zero.");
        method("TypeAt",optionalPath,"String","Retorna Object, Array, String, Number, Boolean ou Null. Caminho vazio seleciona a raiz.");
        method("CountAt",optionalPath,"Long","Conta itens de um array ou chaves de um objeto.");
        method("IsNullAt",path,"Boolean","Testa se o nó no caminho é null. Caminho ausente gera erro 9.");
        method("GetJsonAt",path,"String","Serializa apenas o valor no caminho, inclusive objetos e arrays.");
        method("SetJsonAt",path+", Texto As String","Boolean","Insere ou substitui um valor JSON validado. Use /- para acrescentar ao final de um array.");
        method("SetNullAt",path,"Boolean","Grava null no caminho indicado.");
        method("RemoveAt",path,"Boolean","Remove a chave ou o item do array. Retorna False se ausente. A raiz não pode ser removida.");
        for(const auto& type:QStringList{"String","Long","Double","Boolean"}){
            method("Get"+type,keyArg,type,type=="Long"?"Lê um inteiro JSON de 64 bits sem arredondamento.":"Lê o valor tipado de uma chave existente no objeto raiz.");
            method("Set"+type,keyArg+", Valor As "+type,"Boolean","Insere ou atualiza uma chave do objeto raiz.");
            method("Get"+type+"At",path,type,"Lê o valor no caminho JSON Pointer, que pode conter índices base zero.");
            method("Set"+type+"At",path+", Valor As "+type,"Boolean","Grava o valor no caminho indicado. Use /- para acrescentar ao final de um array.");
        }
    }else if(key=="stream"){
        add("File","String","Caminho absoluto: atribuir fecha o anterior e abre o arquivo com Mode e Encoding. Vazio fecha.");
        add("Mode","String","Modo da próxima abertura: Read (padrão), Write (trunca) ou Append.");
        add("Encoding","String","Codificação de texto da próxima abertura: UTF-8 (padrão), ANSI ou UTF-16LE.");
        add("NewLine","String","Quebra gravada por WriteLine. Padrão vbCrLf; aceita vbLf e vbCr. A alteração vale na próxima linha gravada.");
        add("IsOpen","Boolean","Indica se há um arquivo aberto.");
        add("Eof","Boolean","Indica fim da leitura, sem avançar a posição.");
        add("Position","Long","Posição em bytes, base zero. Use Seek para mudar.");
        auto method=[&](const QString& name,const QString& args,const QString& type,const QString& description){out.push_back({name,object+"."+name+"("+args+") As "+type,description,{},type,false});};
        method("ReadLine",{},"String","Lê uma linha sem a quebra. Use Eof antes de ler; erro 62 no fim do arquivo.");
        method("WriteLine","Texto As String","Boolean","Grava o texto na codificação selecionada, seguido de NewLine (vbCrLf por padrão).");
        method("ReadBytes","Buffer() As Byte [, Quantidade As Long]","Long","Lê até Quantidade bytes. Retorna a quantidade lida, inclusive zero no fim do arquivo.");
        method("WriteBytes","Buffer() As Byte [, Quantidade As Long]","Long","Grava bytes a partir do primeiro elemento do buffer, sem conversão de texto.");
        method("ReadType","ByRef Destino As Type","Boolean","Lê um registro de largura fixa. False no fim; registro incompleto gera erro e não altera o destino.");
        method("WriteType","Registro As Type","Boolean","Grava um registro com seu layout binário.");
        method("Seek","Posição As Long","Boolean","Posiciona por deslocamento absoluto em bytes.");
        method("Flush",{},"Boolean","Descarrega a gravação pendente.");
        method("Close",{},"Boolean","Fecha o arquivo. Mode e Encoding permanecem configurados.");
    }else if(key=="split"){
        out.push_back({"Text",object+".Text As String","Texto da instancia. Atribuir sempre reinicia a enumeracao e o indice de tokens; snapshot por valor.",{},"String",false});
        out.push_back({"Delimiter",object+".Delimiter As String","Separador literal completo, com uma ou varias unidades. Padrao espaco. Vazio devolve o texto inteiro em um token; alterar reinicia.",{},"String",false});
        out.push_back({"Compare",object+".Compare As Long","vbBinaryCompare e o padrao. Aceita vbTextCompare e vbUseCompareOption (binario); alterar reinicia.",{},"Long",false});
        add("Value","String","Token atual; pode ser vazio e ainda valido quando Success=True.");
        add("Index","Long","Posicao base 1 do token atual no texto, nao sua ordem. Zero apos fim/reset.");
        add("Length","Long","Comprimento do token atual em unidades ANSI/UTF-16; zero e valido para campo vazio.");
        add("Success","Boolean","Indica token atual valido. Consultar nao avanca.");
        out.push_back({"Next",object+".Next() As Boolean","Avanca para o proximo token, preservando campos vazios e final. False no fim, sem reinicio automatico.",{},"Boolean",false});
        out.push_back({"Reset",object+".Reset()","Reinicia enumeracao e limpa resultado, preservando configuracao e indice interno de limites.",{}, {},false});
        out.push_back({"Token",object+".Token(indice As Long) As String","Consulta direta base 1. Nao altera cursor, resultado ou Success. Indice inexistente gera erro 9. Guarda apenas limites, materializando a String solicitada.",{},"String",false});
    }else if(key=="system"){
        add("Version","String","Versão atual do ScriptPIE no formato MAJOR.MINOR.PATCH. Somente leitura.");
        add("ProcessId","Long","PID do processo que hospeda o ScriptPIE. Somente leitura.");
        add("Affinity","ULong","Lê ou altera a afinidade do processo que hospeda o ScriptPIE, incluindo a IDE. A alteração é imediata.");
        add("FPS","Integer","Configuração gravável 0..1000; 0 é Máximo. O script altera a próxima espera e prevalece sobre a taxa inicial do combo. Todos os modos descansam pelo menos 1 ms após o trabalho.");
        add("CycleInstructionLimit","Long","Limite de passos do interpretador por ciclo. Padrão 50000, máximo 10000000, 0 desliga. Vale a partir do próximo ciclo; configure na Inicialização para aplicar desde o primeiro. O F12 permanece disponível.");
        add("DeltaTimer","Double","Milissegundos reais entre inícios dos ciclos, inclusive frações; primeiro zero. Snapshot congelado, inclui tempo de pausa ao chegar ao próximo ciclo.");
        add("Elapsed","Double","Segundos monotônicos desde a primeira captura da execução; primeiro zero. Somente leitura.");add("Interval","Double","Segundos reais entre capturas/inícios dos ciclos; primeiro zero. Somente leitura.");add("Cycle","Long","Índice do ciclo, começando em zero; somente leitura.");
    }else if(key=="bluetooth"){
        add("Available","Boolean","Indica se há um rádio Bluetooth ativo no Windows. Somente leitura.");
        add("RadioName","String","Nome do adaptador Bluetooth local. Somente leitura.");
        add("RadioAddress","String","Endereço MAC do adaptador Bluetooth local (ex.: \"00:1A:7D:DA:71:13\"). Somente leitura.");
        add("Busy","Boolean","True enquanto uma varredura ou pareamento estiver em andamento em segundo plano.");
        add("Status","String","Estado atual: \"Unavailable\", \"Idle\", \"Scanning\", \"Pairing\", \"Done\" ou \"Error\".");
        add("LastMessage","String","Mensagem amigável de andamento ou resultado da última operação Bluetooth.");
        add("LastError","String","Diagnóstico técnico da última falha Bluetooth (vazio se sem erro).");
        add("Count","Long","Quantidade de dispositivos no último inventário/varredura Bluetooth.");
        vjMethod("Refresh",{},{},"Atualiza imediatamente a lista de dispositivos já lembrados/conectados no Windows.");
        vjMethod("StartScan","Optional TimeoutSeconds As Long = 8","Boolean","Inicia varredura ativa de dispositivos Bluetooth próximos em segundo plano (1 a 60 s).");
        vjMethod("StopScan",{},{},"Cancela a varredura ou o pareamento Bluetooth em andamento.");
        vjMethod("Name","Indice As Long","String","Nome do dispositivo na posição base 1 (1..Bluetooth.Count).");
        vjMethod("Address","Indice As Long","String","Endereço MAC do dispositivo na posição base 1.");
        vjMethod("Connected","Indice As Long","Boolean","Indica se o dispositivo está conectado.");
        vjMethod("Remembered","Indice As Long","Boolean","Indica se o dispositivo está salvo/pareado no Windows.");
        vjMethod("Authenticated","Indice As Long","Boolean","Indica se o dispositivo está autenticado.");
        vjMethod("ClassOfDevice","Indice As Long","Long","Código Class of Device (CoD) Bluetooth do dispositivo (Wiimote = 0x002504).");
        vjMethod("PairWiimote","Optional Mode As String = \"Auto\", Optional TimeoutSeconds As Long = 15","Boolean","Entra em busca contínua por Wii Remote e pareia automaticamente com o PIN binário correto: \"Auto\" tenta SYNC (permanente) e cai para 1+2 (temporário); ativa o serviço HID.");
        vjMethod("Pair","Address As String, Optional Pin As String = \"\"","Boolean","Inicia pareamento Bluetooth genérico pelo endereço MAC com PIN opcional.");
        vjMethod("EnableHid","Address As String","Boolean","Ativa o serviço HID em um dispositivo Bluetooth já pareado.");
        vjMethod("Remove","Address As String","Boolean","Remove/despareia um dispositivo Bluetooth pelo endereço MAC.");
        vjMethod("RemoveWiimotes",{},"Long","Remove todos os Wii Remotes lembrados no Windows e retorna quantos foram removidos.");
    }else if(key=="audio"){
        add("Available","Boolean","Indica se há um dispositivo padrão de saída de áudio ativo no Windows. Somente leitura.");
        add("Volume","Double","Volume mestre do dispositivo padrão de saída do Windows (0..100). Leitura e escrita.");
        add("Muted","Boolean","Estado mudo do dispositivo padrão de saída do Windows. Leitura e escrita.");
        add("Peak","Double","Nível de pico ao vivo (VU 0.0..1.0) da saída de áudio padrão. Somente leitura.");
        add("DeviceName","String","Nome amigável do dispositivo padrão de saída de áudio. Somente leitura.");
        add("MicAvailable","Boolean","Indica se há um microfone padrão ativo no Windows. Somente leitura.");
        add("MicVolume","Double","Volume do microfone padrão do Windows (0..100). Leitura e escrita.");
        add("MicMuted","Boolean","Estado mudo do microfone padrão do Windows. Leitura e escrita.");
        add("MicPeak","Double","Nível de pico ao vivo (VU 0.0..1.0) do microfone padrão. Somente leitura.");
        add("MicDeviceName","String","Nome amigável do microfone padrão. Somente leitura.");
        add("ActiveVoices","Long","Quantidade de vozes atualmente em reprodução no mixer do ScriptPIE. Somente leitura.");
        add("LastError","String","Diagnóstico da última operação de áudio (vazio se sem erro). Somente leitura.");
        vjMethod("AppVolume","Target As Any","Double","Consulta o volume (0..100) da sessão de áudio de um aplicativo (nome do executável ou PID); retorna -1 se ausente.");
        vjMethod("SetAppVolume","Target As Any, Volume As Double","Boolean","Ajusta o volume (0..100) da sessão de áudio de um aplicativo (nome do executável ou PID).");
        vjMethod("AppMuted","Target As Any","Boolean","Consulta se a sessão de áudio de um aplicativo está em mudo.");
        vjMethod("SetAppMuted","Target As Any, Muted As Boolean","Boolean","Ativa ou desativa o mudo da sessão de áudio de um aplicativo.");
        vjMethod("Play","File As String, Optional Volume As Double = 100, Optional Pan As Double = 0","Boolean","Toca um arquivo WAV ou MP3 em segundo plano (polifônico, não bloqueante).");
        vjMethod("Beep","Optional Frequency As Double = 880, Optional DurationMs As Double = 150, Optional Volume As Double = 50, Optional Wave As Long = AudioWave.Sine","Boolean","Gera e toca imediatamente um tom sintetizado com rampa anti-clique.");
        vjMethod("PlayPCM","ByRef Samples() As Short, SampleRate As Long, Optional Channels As Long = 1, Optional Volume As Double = 100, Optional Pan As Double = 0","Boolean","Toca diretamente um buffer Short() PCM16 em segundo plano.");
        vjMethod("StopAll",{},{},"Interrompe imediatamente todos os sons em reprodução no ScriptPIE.");
    }else if(key=="sound"){
        add("Volume","Double","Volume desta faixa/efeito (0..100). Leitura e escrita.");
        add("Pan","Double","Balanço estéreo (-100 esquerda, 0 centro, +100 direita). Leitura e escrita.");
        add("Speed","Double","Velocidade/pitch de reprodução (0.25 a 4.0, padrão 1.0). Leitura e escrita.");
        add("Looping","Boolean","Define se o som repete em ciclo contínuo. Leitura e escrita.");
        add("Position","Double","Posição atual da reprodução em segundos (leitura e busca/seek).");
        add("Playing","Boolean","True enquanto esta instância estiver tocando (não pausada). Somente leitura.");
        add("Paused","Boolean","True enquanto estiver pausada. Somente leitura.");
        add("Loaded","Boolean","True se há um áudio carregado nesta instância. Somente leitura.");
        add("Duration","Double","Duração total do áudio carregado em segundos. Somente leitura.");
        add("SampleRate","Long","Taxa de amostragem do áudio carregado em Hz. Somente leitura.");
        add("Channels","Long","Quantidade de canais do áudio carregado (1 mono, 2 estéreo). Somente leitura.");
        add("LastError","String","Diagnóstico do último erro desta instância Sound. Somente leitura.");
        vjMethod("Load","File As String","Boolean","Carrega e decodifica um arquivo WAV ou MP3 para esta instância Sound.");
        vjMethod("LoadPCM","ByRef Samples() As Short, SampleRate As Long, Optional Channels As Long = 1","Boolean","Carrega amostras PCM16 diretamente de um array Short().");
        vjMethod("Play","Optional Looping As Boolean = False","Boolean","Inicia (ou reinicia) a reprodução do áudio carregado.");
        vjMethod("Pause",{},{},"Pausa a reprodução mantendo a posição atual.");
        vjMethod("Resume",{},{},"Retoma a reprodução a partir da posição pausada.");
        vjMethod("Stop",{},{},"Para a reprodução e retorna a posição para 0.");
        vjMethod("Close",{},{},"Para e libera o buffer de áudio carregado.");
    }else if(key=="audiowave"){
        for(const auto& name:QStringList{"Sine","Square","Saw","Triangle"})add(name,"Long","Forma de onda "+name+" para Audio.Beep.");
    }else if(key=="err"){
        for(const auto& name:QStringList{"Number","Line","Column","Document","LastDllError"})add(name,"Long",name=="LastDllError"?"GetLastError capturado imediatamente após a DLL, preservando DWORD com sinal. Persiste entre ciclos e Err.Clear.":"Metadado do erro recuperável, somente leitura. Document: 0=Loop, 1=Funções; linha/coluna de origem.");
        for(const auto& name:QStringList{"Description","Source"})add(name,"String","Descrição ou rotina de origem do erro recuperável; somente leitura.");
        out.push_back({"Clear","Err.Clear()","Limpa o erro recuperável, preservando LastDllError.",{}, {},false});
    }else if(key=="debug")out.push_back({"Print","Debug.Print(valor)","Registra o valor no Log da IDE. A inspeção do editor nunca executa esta chamada.",{}, {},false});
    return out;
}
}
