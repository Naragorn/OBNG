// Every flow of the device call census's sorting and line (plugin/src/DeviceCallCensusLogic.h).

#include "Check.h"
#include "DeviceCallCensusLogic.h"

#include <cstring>
#include <string>

using namespace obng::plugin::device_call_census;

int main() {
	Section("The names follow d3d9.h's order");
	{
		Check(std::strcmp(CallName(17), "Present") == 0 && std::strcmp(CallName(82), "DrawIndexedPrimitive") == 0, "Present 17, DrawIndexedPrimitive 82");
		Check(std::strcmp(CallName(57), "SetRenderState") == 0 && std::strcmp(CallName(118), "CreateQuery") == 0, "SetRenderState 57, CreateQuery the last, 118");
		Check(std::strcmp(CallName(94), "SetVertexShaderConstantF") == 0 && std::strcmp(CallName(109), "SetPixelShaderConstantF") == 0, "the constants at 94 and 109");
		Check(std::strcmp(CallName(kQueryGetData), "Query::GetData") == 0 && std::strcmp(CallName(kCalls), "?") == 0, "the resources after the device; past them '?'");
	}

	Section("The kinds");
	{
		Check(KindOf(82, 0) == kQueued && KindOf(57, 0) == kQueued && KindOf(17, 0) == kQueued, "draws, states and Present are queued");
		Check(KindOf(58, 0) == kState && KindOf(95, 0) == kState && KindOf(70, 0) == kState, "Get*s of the state and ValidateDevice: from the copy");
		Check(KindOf(23, 0) == kCreates && KindOf(118, 0) == kCreates, "Create*: made on the calling thread");
		Check(KindOf(38, 0) == kCreates && KindOf(64, 0) == kCreates && KindOf(18, 0) == kCreates, "Get*s that hand out an object count as creates");
		Check(KindOf(1, 0) == kRefcount && KindOf(2, 0) == kRefcount && KindOf(0, 0) == kRefcount, "QueryInterface, AddRef, Release");
		Check(KindOf(32, 0) == kReads && KindOf(33, 0) == kReads && KindOf(kQueryGetData, 0) == kReads, "read-backs and a query's answer drain the queue");
		Check(KindOf(3, 0) == kReads && KindOf(16, 0) == kReads && KindOf(85, 0) == kReads, "TestCooperativeLevel, Reset, ProcessVertices wait too");
		Check(KindOf(kVertexBufferLock, kLockDiscard) == kRenamed && KindOf(kIndexBufferLock, kLockNoOverwrite) == kRenamed, "a buffer's DISCARD or NOOVERWRITE lock: renamed");
		Check(KindOf(kVertexBufferLock, 0) == kInPlace && KindOf(kVertexBufferLock, kLockReadOnly | kLockDiscard) == kReads, "plain: in place; READONLY wins: a read");
		Check(KindOf(kTextureLockRect, kLockDiscard) == kRenamed && KindOf(kSurfaceLockRect, kLockNoOverwrite) == kInPlace, "a texture's NOOVERWRITE is no rename");
		Check(KindOf(kCubeTextureLockRect, kLockReadOnly) == kReads && KindOf(kSurfaceGetDC, 0) == kInPlace, "a cube's read; a surface's DC in place");
		Check(KindOf(kVertexBufferUnlock, 0) == kQueued && KindOf(kQueryIssue, 0) == kQueued, "unlocks and a query's issue are queued");
	}

	Section("The census: frames, kinds by caller and thread, the line");
	{
		static Census c;
		c.Note(kPresentSlot, kExe, true, 0);
		c.Note(kPresentSlot, kExe, false, 0);
		Check(c.Frames() == 1, "a Present on another thread is no frame");
		for (int i = 0; i < 10; ++i) {
			c.Note(82, kObng, true, 0);
		}
		c.Note(kVertexBufferLock, kExe, true, 0);
		c.Note(kVertexBufferLock, kExe, true, kLockDiscard);
		c.Note(32, kObvr, true, 0);
		c.Note(kTextureLockRect, kOther, false, 0);
		c.Note(kCalls, kExe, true, 0);
		Check(c.Calls(82, true) == 10 && c.Calls(kVertexBufferLock, true) == 2, "counted by call");
		Check(c.Kinds(kInPlace, kExe, true) == 1 && c.Kinds(kRenamed, kExe, true) == 1 && c.Kinds(kReads, kObvr, true) == 1, "by kind and caller");
		Check(c.Kinds(kInPlace, kOther, false) == 1 && c.Kinds(kInPlace, kOther, true) == 0, "another thread's apart");
		char line[2000];
		c.Format(line, sizeof(line), 3);
		const std::string text(line);
		Check(text.find("1 frames; a frame on the render thread: queued 11.0") != std::string::npos, "queued: ten draws and the Present");
		Check(text.find("in place 1.0 reads 1.0") != std::string::npos, "the waits by kind");
		Check(text.find("by caller: Oblivion.exe 1.0 OBNG 0.0 OBVR 1.0 other 0.0") != std::string::npos, "the waits by caller");
		Check(text.find("other threads a frame: queued 1.0") != std::string::npos && text.find("in place 1.0 reads 0.0; the render") != std::string::npos, "the other threads");
		Check(text.find("waits: GetRenderTargetData 1.00 VB::Lock 2.00;") != std::string::npos, "the waiting calls by name");
		Check(text.find("commonest calls: DrawIndexedPrimitive 10.0 (OBNG 100 %) VB::Lock 2.0 (Oblivion.exe 100 %)") != std::string::npos, "the commonest first, with their callers");
		Check(c.RenderCalls(82, kObng) == 10 && c.RenderCalls(kTextureLockRect, kOther) == 0, "the render thread's calls by caller; another thread's not");
		c.Note(82, kExe, true, 0);
		c.Format(line, sizeof(line), 1);
		Check(std::string(line).find("DrawIndexedPrimitive 11.0 (Oblivion.exe 9 %, OBNG 91 %)") != std::string::npos, "several callers in their order");
		c.Clear();
		Check(c.Frames() == 0 && c.Calls(82, true) == 0, "cleared");
		c.Format(line, sizeof(line), 3);
		Check(std::string(line).find("0 frames") != std::string::npos, "an empty window formats");
		char small[40];
		c.Format(small, sizeof(small), 3);
		Check(std::strlen(small) < sizeof(small), "a short buffer stays terminated");
	}

	return Failures();
}
