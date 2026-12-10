Attribute VB_Name = "BasAffinity"
Option Explicit

Private Declare Function SetProcessAffinityMask Lib "kernel32" (ByVal hProcess As Long, ByVal dwProcessAffinityMask As Long) As Long
Private Declare Function GetProcessAffinityMask Lib "kernel32" (ByVal hProcess As Long, lpProcessAffinityMask As Long, lpSystemAffinityMask As Long) As Long
'Private Declare Function GetCurrentProcess Lib "kernel32" () As Long
Private Declare Function OpenProcess Lib "kernel32" (ByVal dwDesiredAccess As Long, ByVal bInheritHandle As Long, ByVal dwProcessId As Long) As Long
Private Declare Function CloseHandle Lib "kernel32" (ByVal hObject As Long) As Long
Private Declare Function GetWindowThreadProcessId Lib "user32" (ByVal hWnd As Long, lpdwProcessId As Long) As Long

Private Const PROCESS_SET_INFORMATION = (&H200&)
Private Const PROCESS_QUERY_INFORMATION = (&H400&)


Public Enum CPU_Array
CPU0 = 1
CPU1 = 2
CPU2 = 4
CPU3 = 8
CPUall = 15
End Enum

Public Process_Array() As String



Function AffinityProcessIsOpen() As Boolean
Dim HSnapshot As Long
Dim Info As PROCESSENTRY32
Dim FirPro As Long
    
Dim nBuffer As Boolean
    
nBuffer = False

If nAffinity = True Then
HSnapshot = CreateToolhelpSnapshot(TH32CS_SNAPPROCESS, 0)
Info.dwSize = Len(Info)
FirPro = ProcessFirst(HSnapshot, Info)

    Do While FirPro <> 0
        If Info.th32ProcessID > 4 Then
            If Is_On_List(Left$(Info.szexeFile, InStr(1, Info.szexeFile, Chr$(0), vbBinaryCompare) - 1)) Then
            nBuffer = True
            Exit Do
            End If
        End If
    
        Info.dwSize = Len(Info)
        FirPro = ProcessNext(HSnapshot, Info)
    Loop

CloseHandle HSnapshot
End If

AffinityProcessIsOpen = nBuffer
End Function

Public Sub ChangeAllProcessAffinity()
Dim HSnapshot As Long
Dim Info As PROCESSENTRY32
Dim FirPro As Long
    
HSnapshot = CreateToolhelpSnapshot(TH32CS_SNAPPROCESS, 0)
Info.dwSize = Len(Info)
FirPro = ProcessFirst(HSnapshot, Info)

Do While FirPro <> 0
    If Info.th32ProcessID > 4 Then
        If Is_On_List(Left$(Info.szexeFile, InStr(1, Info.szexeFile, Chr$(0), vbBinaryCompare) - 1)) Then
        Call SetProcessAffinity(Info.th32ProcessID, CPU1)
        Else
        Call SetProcessAffinity(Info.th32ProcessID, CPU0)
        End If
    End If
   Info.dwSize = Len(Info)
   FirPro = ProcessNext(HSnapshot, Info)
Loop

CloseHandle HSnapshot

End Sub

Sub Load_Affinity_File()
Dim nCountTemp As Long
Dim nBuffer As String

    Open App_Path() & "\Affinity.txt" For Input As #5
    
    ReDim Process_Array(1 To 1)
    nCountTemp = 1
    
    Do Until EOF(5)
    Line Input #5, nBuffer
    
        If Len(nBuffer) > 4 Then
            If UBound(Process_Array()) < nCountTemp Then
            ReDim Preserve Process_Array(1 To nCountTemp)
            End If
        Process_Array(nCountTemp) = UCase$(Trim$(nBuffer))
        nCountTemp = nCountTemp + 1
        End If
    Loop
    
    Close #5
    Reset
End Sub

Function Is_On_List(nString As String) As Boolean
Dim I As Long

Is_On_List = False

For I = LBound(Process_Array()) To UBound(Process_Array())
    If UCase$(Process_Array(I)) = UCase$(Trim$(nString)) Then
    Is_On_List = True
    Exit For
    End If
Next I
End Function


Sub SetCoreToCurrentProcess()
Dim nProcessId As Long

nProcessId = GetCurrentProcessId()

If nCoreToRun > 0 And nProcessId > 4 And nCoreToRun < 16 Then
Call SetProcessAffinity(nProcessId, nCoreToRun)
End If
End Sub

Sub SetProcessAffinity(nProcess As Long, nCPU As CPU_Array)

   Dim idThread As Long
   Dim idProcess As Long
   Dim ProcessAffinity As Long
   Dim SystemAffinity As Long
   Dim lRet As Long
   Dim hProcess As Long

   idProcess = nProcess

   If idProcess Then
      hProcess = OpenProcess(PROCESS_QUERY_INFORMATION Or _
         PROCESS_SET_INFORMATION, False, idProcess)
      lRet = GetProcessAffinityMask(hProcess, ProcessAffinity, _
         SystemAffinity)
      ProcessAffinity = nCPU ' this sets the process to only run on CPU 0
                          ' for CPU 1 only use 2 and for CPUs 1 & 2 use 3
      lRet = SetProcessAffinityMask(hProcess, ProcessAffinity)
      CloseHandle (hProcess)
   End If

End Sub

