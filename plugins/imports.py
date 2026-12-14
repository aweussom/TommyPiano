from plugins.build import *
stubs=OUT/'imports'
stubs.mkdir(exist_ok=True)
def stub(name,symbols,classes=''):
    lib='/usr/lib/libobjc.A.dylib' if name=='objc' else f'/System/Library/Frameworks/{name}.framework/Versions/{"C" if name in ["AppKit","Foundation"] else "A"}/{name}'
    targets='[ arm64-macos, x86_64-macos ]'
    lines=['--- !tapi-tbd','tbd-version: 4',f'targets: {targets}',f'install-name: {lib}','exports:',f'  - targets: {targets}']
    if symbols: lines.append('    symbols: [ '+', '.join('_'+sym for sym in symbols.split())+' ]')
    if classes: lines.append('    objc-classes: [ '+', '.join(classes.split())+' ]')
    (stubs/('lib'+name+'.tbd')).write_text('\n'.join(lines)+'\n...\n')
stub('objc','objc_alloc_init objc_release objc_alloc objc_autorelease objc_retain objc_opt_self objc_opt_class objc_retainAutoreleaseReturnValue objc_claimAutoreleasedReturnValue objc_retainAutoreleasedReturnValue objc_msgSend objc_msgSendSuper2 objc_msgSend_stret objc_msgSendSuper2_stret objc_autoreleasePoolPush objc_autoreleasePoolPop _objc_empty_cache objc_enumerationMutation __objc_personality_v0 objc_exception_throw','NSObject')
stub('Foundation','','NSString NSDictionary NSArray NSNumber NSBundle NSTimer NSAutoreleasePool NSData NSURL NSNotification NSProcessInfo NSFileManager NSValue NSMutableDictionary NSAttributedString')
stub('AppKit','NSFontAttributeName NSForegroundColorAttributeName NSRectFill','NSView NSWindow NSApplication NSMenu NSMenuItem NSBezierPath NSColor NSFont NSImage NSSavePanel NSOpenPanel NSPopUpButton NSAlert NSGraphicsContext NSScreen')
stub('AudioToolbox','AudioQueueNewOutput AudioQueueAllocateBuffer AudioQueueEnqueueBuffer AudioQueueStart AudioQueueStop AudioQueueDispose AudioUnitGetProperty AudioUnitSetParameter AUParameterSet AUParameterListenerNotify')
stub('CoreMIDI','MIDIClientCreate MIDIClientDispose MIDIInputPortCreate MIDIOutputPortCreate MIDIGetNumberOfSources MIDIGetSource MIDIGetNumberOfDestinations MIDIGetDestination MIDIPortConnectSource MIDIPortDisconnectSource MIDIPortDispose MIDIObjectGetStringProperty kMIDIPropertyDisplayName MIDISend MIDIPacketListInit MIDIPacketListAdd')
stub('CoreFoundation','__CFConstantStringClassReference CFRelease CFRetain CFArrayCreate kCFTypeArrayCallBacks CFStringCreateWithCString CFDictionaryGetValue CFNumberGetValue CFDataGetLength CFDataGetBytePtr CFGetTypeID CFDataGetTypeID CFDictionaryGetTypeID')
