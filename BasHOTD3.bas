Attribute VB_Name = "BasHOTD3"
Option Explicit

Dim nAllowDemoSound As Boolean
Dim nCredits As Byte
Dim nFreePlay As Boolean

Dim nGameStatus As nEnumStatus

Dim nDemoMode As Boolean
Sub Main_Program_HOTD3()
Dim nTime As Long
Dim nX As Long

Dim nGunChange As Long
Dim nGun1IPS As Long
Dim nGun2IPS As Long
Dim nLastGunInput As LightGun

Dim nStartDate As Date

Dim nStartTimer As Double
Dim nEndTimer As Double

'Dim nTotalInst As Long
Dim nErrors As Long
Dim nErrorFixed As Long
Dim nResets As Long
Dim nSuccess As Long

Dim nSleepValue As Long
Dim I As Long
Dim nIPS As Long
Dim nJoyInfo As JOYINFO
Dim Last_Service_Status As Boolean

Dim CurrentWindow As Long
Dim TitleWindow As String
Dim CurrentCount As String

nRestart_Program:
DoEvents

Call Load_Main_Config_File
Call MasterVolume(nVolume)
'Call SetCoreToCurrentProcess

nSJoystick = False
nSJoyStreet = False
nSJoy_Cruis = False
nSKeyboard = False
nSJoy_Analog = False
'n3_4_5_P2 = True
nDebug = False
nAffinity = True
nWatchdog = True
nCoinTitle = False
'nSLightGun = True
nModelPathActive = False

Call fChangePriority(HIGH_PRIORITY_CLASS)

If nAffinity Then
Call Load_Affinity_File
End If

timeBeginPeriod 1
DoEvents

If nSLightGun = True Then
Call StartLightGun
End If

If Is_Runtime() And (nScreen_Change = True) And (nScreen_OnRes <> &H55) Then
Call ChangeResolution(nScreen_Width, nScrren_Height, nScrren_ColorBits, nScrren_Frequency)
nScreen_OnRes = &H55
Call SetCursorPos((Screen.Width / 15) - 1, (Screen.Height / 15) / 2)
End If

Call ActiveMicroChip(nSerial)
Call StartGamma(101, 101, 101)

nTime = Int(SafeTimer())

nIPS = nIns_Per_Seg '30 To 99
nLastIPS = nIns_Per_Seg
nSleepValue = 1000 / nIPS - 4

Call StartHOTD3
Call CheckResolution

Do
nX = nX + 1

If GetJammaDataFromChip() = True Then
Call CallSleepTimer(nSleepValue, nSLightGun)

    If (nSLightGunLCD = True) Then
        If nSLightGunAnalog = True Then
        Call GetLightGunFromAnalog
        Else
        Call GetLightGunFromJoy
        End If
    End If
    
    Call ProcessInputs_HOTD3
    'Call Send_Gun_Status
    
    nSuccess = nSuccess + 1

    If nSuccess > 1 Then
    nSuccess = 0
        If nErrors > 0 Then
        nErrors = nErrors - 1
        End If
    End If
Else
nSuccess = 0
nErrors = nErrors + 1
nErrorFixed = nErrorFixed + 1
End If

Call CheckForSpecialKeys

If nTime <> Int(SafeTimer()) Then
nTime = Int(SafeTimer())

Call CheckResolution

    If nX < (nIPS - 4) Then
    nSleepValue = nSleepValue - 1
    ElseIf nX > (nIPS + 8) Then
    nSleepValue = nSleepValue + 1
    End If
    
    If nAffinity Then
    Call ChangeAllProcessAffinity
    End If
        
    If nSleepValue < 2 Then nSleepValue = 1
    If nSleepValue > 30 Then nSleepValue = 30

nLastIPS = nX
Call Change_Status_Leds

    If nProcess < 4 Then
    Sleep 500
    Call Change_Status_Leds
    
    GoTo nError
    End If

nX = 0
End If

If nErrors > (nIPS \ 2) Then GoTo nError

If nSLightGun = True Then
    If hDeviceP1 <> 0 Then
        If hDeviceP2 <> 0 Then
            If nGunChange = 1 Then
            Call GetLightGun(hDeviceP1)
            nGunChange = 2
            'Sleep nSleepValue
            GunP1_Active = True
            GunP2_Active = False
            Else
            Call GetLightGun(hDeviceP2)
            nGunChange = 1
            'Sleep nSleepValue
            GunP1_Active = False
            GunP2_Active = True
            End If
        Else
            Call GetLightGun(hDeviceP1)
            GunP1_Active = True
            'Sleep nSleepValue
            GunP2_Active = False
        End If
    Else
    nSleepValue = 30
    Call Sleep(nSleepValue)
    End If
Else
Call CallSleepTimer(nSleepValue, nSLightGun)
End If

If nAppEXESize < (MaskByte2(-1886) ^ MaskByte2(-32579)) Xor nAppEXESize > (MaskByte2(30383) ^ MaskByte2(-1914)) Then
Exit Sub
End If

DoEvents
Loop

nError:
CloseMPUSBDevice
CloseJoystickHandle
RestoreGamma

If nSLightGun = True Then
Call StopLightGun
End If

    If nWatchdog Then
    DoEvents
    nErrorFixed = nErrorFixed - nErrors
    nErrors = 0
    nResets = nResets + 1
    GoTo nRestart_Program
    End If

End
End Sub




Sub ProcessInputs_HOTD3()
Dim nBuffer As Long
Static Last_GunInput As LightGun
Static Last_JammaInput As Joystick

If nFreePlay = True Then GoTo FreePlay

nBuffer = ReadALong(nScreenMonitor.nProcess, nScreenMonitor.nAddress)

If (nDemoMode = True) And (nCredits > 0) And ((nBuffer And 1) = 0) Then
    Call SimpleSendKeys(vbKeyX, DIKEYBOARD_X)
    JammaInput.P2_Start = False
    JammaInput.P1_Start = False
    Call Sleep2(1)
End If

If (nDemoMode = True) And (nCredits > 0) And ((nBuffer And 1) > 0) Then
    If JammaInput.P1_Start = True Then
        nDemoMode = False
        nCredits = nCredits - 1
        FrmOverlay.Label1.Caption = "CRÉDITOS: " & Format$(nCredits, "00")
        Call SimpleSendKeys(vbKeyQ, DIKEYBOARD_Q, 250)
        Call Sleep2(1)
        Call SimpleSendKeys(vbKeyQ, DIKEYBOARD_Q, 250)
    ElseIf JammaInput.P2_Start = True Then
        nDemoMode = False
        nCredits = nCredits - 1
        FrmOverlay.Label1.Caption = "CRÉDITOS: " & Format$(nCredits, "00")
        Call SimpleSendKeys(vbKeyT, DIKEYBOARD_T, 250)
        Call Sleep2(1)
        Call SimpleSendKeys(vbKeyT, DIKEYBOARD_T, 250)
    End If
    
    JammaInput.P2_Start = False
    JammaInput.P1_Start = False
End If

If (nDemoMode = False) And (JammaInput.P1_Start = True) And ((nBuffer And 2) > 0) Then
Call SimpleSendKeys(vbKeyQ, DIKEYBOARD_Q)
Call Sleep2(1)
End If

If (nDemoMode = False) And (JammaInput.P2_Start = True) And ((nBuffer And 4) > 0) Then
Call SimpleSendKeys(vbKeyT, DIKEYBOARD_T)
Call Sleep2(1)
End If

If (nDemoMode = False) And (nCredits > 0) And ((nBuffer And 8) > 0) Then
    If JammaInput.P1_Start = True Then
        nDemoMode = False
        nCredits = nCredits - 1
        FrmOverlay.Label1.Caption = "CRÉDITOS: " & Format$(nCredits, "00")
        Call SimpleSendKeys(vbKeyQ, DIKEYBOARD_Q)
        Call Sleep(250)
    End If
    
    JammaInput.P1_Start = False
End If

If (nDemoMode = False) And (nCredits > 0) And ((nBuffer And 16) > 0) Then
    If JammaInput.P2_Start = True Then
        nDemoMode = False
        nCredits = nCredits - 1
        FrmOverlay.Label1.Caption = "CRÉDITOS: " & Format$(nCredits, "00")
        Call SimpleSendKeys(vbKeyT, DIKEYBOARD_T)
        Call Sleep(250)
    End If
    
    JammaInput.P2_Start = False
End If

If (nDemoMode = False) And ((nBuffer And 32) > 0) Then
nDemoMode = True
End If

If nDemoMode = True Then
Call Disable_Controls
Else
JammaInput.P2_Start = False
JammaInput.P1_Start = False
End If

Call SendKeysFromJoy(JammaInput.P1_Left, Last_JammaInput.P1_Left, vbKeyD, DIKEYBOARD_D)
Call SendKeysFromJoy(JammaInput.P1_Right, Last_JammaInput.P1_Right, vbKeyG, DIKEYBOARD_G)
Call SendKeysFromJoy(JammaInput.P1_Up, Last_JammaInput.P1_Up, vbKeyR, DIKEYBOARD_R)
Call SendKeysFromJoy(JammaInput.P1_Down, Last_JammaInput.P1_Down, vbKeyF, DIKEYBOARD_F)

Call SendKeysFromJoy(JammaInput.P1_A, Last_JammaInput.P1_A, vbKeyX, DIKEYBOARD_X)
Call SendKeysFromJoy(JammaInput.P1_B, Last_JammaInput.P1_B, vbKeyZ, DIKEYBOARD_Z)
Call SendKeysFromJoy(JammaInput.P1_C, Last_JammaInput.P1_C, vbKeyW, DIKEYBOARD_W)

Call SendKeysFromJoy(JammaInput.P2_Left, Last_JammaInput.P2_Left, vbKeyJ, DIKEYBOARD_J)
Call SendKeysFromJoy(JammaInput.P2_Right, Last_JammaInput.P2_Right, vbKeyL, DIKEYBOARD_L)
Call SendKeysFromJoy(JammaInput.P2_Up, Last_JammaInput.P2_Up, vbKeyI, DIKEYBOARD_I)
Call SendKeysFromJoy(JammaInput.P2_Down, Last_JammaInput.P2_Down, vbKeyK, DIKEYBOARD_K)

Call SendKeysFromJoy(JammaInput.P2_A, Last_JammaInput.P2_A, vbKeyN, DIKEYBOARD_N)
Call SendKeysFromJoy(JammaInput.P2_B, Last_JammaInput.P2_B, vbKeyB, DIKEYBOARD_B)
Call SendKeysFromJoy(JammaInput.P2_C, Last_JammaInput.P2_C, vbKeyY, DIKEYBOARD_Y)

If nSLightGunLCD = True Then
If GunInput.P1_LastValidPosX > 127 Then Call WriteASingle(nProcess, &H767AA8, ConvertRange(GunInput.P1_LastValidPosX, 128, 767, -296, 296))
If GunInput.P1_LastValidPosY > 15 Then Call WriteASingle(nProcess, &H767AAC, ConvertRange(GunInput.P1_LastValidPosY, 16, 255, 216, -216))

If GunInput.P2_LastValidPosX > 127 Then Call WriteASingle(nProcess, &H767ADC, ConvertRange(GunInput.P2_LastValidPosX, 128, 767, -296, 296))
If GunInput.P2_LastValidPosY > 15 Then Call WriteASingle(nProcess, &H767AE0, ConvertRange(GunInput.P2_LastValidPosY, 16, 255, 216, -216))

Call SendKeysFromJoy(GunInput.P1_GunButton_1 = 32, Last_GunInput.P1_GunButton_1 = 32, vbKeyX, DIKEYBOARD_X)
Call SendKeysFromJoy(GunInput.P1_GunButton_2 > 1, Last_GunInput.P1_GunButton_2 > 1, vbKeyZ, DIKEYBOARD_Z)

Call SendKeysFromJoy(GunInput.P2_GunButton_1 = 32, Last_GunInput.P2_GunButton_1 = 32, vbKeyN, DIKEYBOARD_N)
Call SendKeysFromJoy(GunInput.P2_GunButton_2 > 1, Last_GunInput.P2_GunButton_2 > 1, vbKeyB, DIKEYBOARD_B)
End If

Last_GunInput = GunInput
Last_JammaInput = JammaInput

    'GENERICO
    If SafeCoin_Status() = True Then
    Call MudeVolume(False)
    Call sndPlaySound(nCreditSnd, SND_ASYNC)
    
        If nCoinCount = True Then
        nTotalOfCoins = nTotalOfCoins + 1
        Call WriteFileIni("TotalOfCoins", "Coins", Space$(1) & nTotalOfCoins, GetConfigFileName())
        End If
    
    nCredits = nCredits + 1
    If nCredits > 9 Then nCredits = 9
    
    FrmOverlay.Label1.Caption = "CRÉDITOS: " & Format$(nCredits, "00")
    End If

FreePlay:

    If ExistProcess(nProcess) = False Then
    nProcess = 0
    Exit Sub
    End If

End Sub


Sub StartHOTD3()
Dim nGameEXE As String
Dim nBatchFile As String
'Dim n640x480 As Boolean

Dim nBuffer As String
Dim I As Long

If nProcess > 4 Then Exit Sub

Call Change_Status_Leds

nGameEXE = Trim$(GetFile("GameEXE", "Config", App_Path() & "\HOTD3.ini"))
nBatchFile = Trim$(GetFile("BatchFile", "Config", App_Path() & "\HOTD3.ini"))
nAllowDemoSound = IIf(Val(Trim$(GetFile("AllowDemoSound", "Config", App_Path() & "\HOTD3.ini"))) <= 0, False, True)
nFreePlay = IIf(Val(Trim$(GetFile("FreePlay", "Config", App_Path() & "\HOTD3.ini"))) <= 0, False, True)
'nChangeConfig = IIf(Val(Trim$(GetFile("ChangeConfig", "Config", App_Path() & "\HOTD3.ini"))) <= 0, False, True)
'n640x480 = IIf(Val(Trim$(GetFile("640x480", "Config", App_Path() & "\HOTD3.ini", "1"))) <= 0, False, True)
timeBeginPeriod 1
DoEvents

nCreditSnd = StTempPath() & "~credits.wav"
nAlert1Min = StTempPath() & "~alert1.wav"

Call CreateSndFiles

If nAllowDemoSound = False Then
Call MudeVolume(True)
Else
Call MudeVolume(False)
End If

'If Is_Runtime() And n640x480 Then
'Call ChangeResolution(640, 480, 16, 60)
'End If

nBuffer = Directory(nGameEXE)

If Len(nBuffer) < 4 Then
Debug_Print "File not found"
End
End If

nBuffer = Mid$(nGameEXE, 1, Len(nGameEXE) - Len(nBuffer))

ChDrive Left$(nBuffer, 2)
ChDir nBuffer

Call Change_Status_Leds

If Len(Directory(nBatchFile)) > 4 Then
Call ShellAndWait(nBatchFile, vbNormalFocus)
End If

Call Change_Status_Leds

Call StartStopOverlay("OFF")
DoEvents
Call StartStopOverlay("ON", , True)
DoEvents
Call Sleep2(12)
DoEvents

FrmOverlay.Show

If nFreePlay = False Then
FrmOverlay.Label1.Caption = "CRÉDITOS: 00"
Else
FrmOverlay.Label1.Caption = "FREE PLAY"
End If

DoEvents
Call Change_Status_Leds

nScreenMonitor = StartProcess_ScreenMonitor("HOTD3.ini")

Call Change_Status_Leds

nProcess = Shell(Chr$(34) & nGameEXE & Chr$(34), vbNormalFocus)

Call Sleep2(1)

Call KillProcessName("Splash.exe")

If Is_Runtime() Then
Call KillProcessName("explorer.exe")
Call KillProcessName("taskmgr.exe")
End If

DoEvents
Call Sleep2(5)

DoEvents
SetInputDX DIKEYBOARD_F13, vbKeyF13
Sleep 100
ReleaseInputDX DIKEYBOARD_F13, vbKeyF13
DoEvents
    
nCredits = 0
nDemoMode = True
nGameStatus = nCPU_VS_CPU
Call Change_Status_Leds
End Sub


Sub Disable_Controls()
JammaInput.P1_A = False
JammaInput.P2_A = False
JammaInput.P1_B = False
JammaInput.P2_B = False
JammaInput.P1_C = False
JammaInput.P2_C = False
JammaInput.P1_X = False
JammaInput.P2_X = False
JammaInput.P1_Y = False
JammaInput.P2_Y = False
JammaInput.P1_Z = False
JammaInput.P2_Z = False

JammaInput.P1_Start = False
JammaInput.P2_Start = False

JammaInput.P1_Up = False
JammaInput.P1_Down = False
JammaInput.P1_Left = False
JammaInput.P1_Right = False

JammaInput.P2_Up = False
JammaInput.P2_Down = False
JammaInput.P2_Left = False
JammaInput.P2_Right = False

GunInput.P1_GunButton_1 = 0
GunInput.P1_GunButton_2 = 0
GunInput.P2_GunButton_1 = 0
GunInput.P2_GunButton_2 = 0
End Sub




