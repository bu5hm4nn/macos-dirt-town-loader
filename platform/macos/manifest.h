#pragma once
#import <Foundation/Foundation.h>
NS_ASSUME_NONNULL_BEGIN
// Internal launcher bridge. No Objective-C or Swift types enter the mod SDK.
FOUNDATION_EXPORT NSDictionary<NSString*,id>* DTMInspectManifest(NSString* text);
FOUNDATION_EXPORT BOOL DTMSkipDataPath(NSString* relative,BOOL topLevel);
FOUNDATION_EXPORT NSDictionary<NSString*,id>* DTMReadArchive(NSString* path,NSString* identifier);
FOUNDATION_EXPORT BOOL DTMOfficialFormat2(NSString* path);
FOUNDATION_EXPORT NSString* DTMTestMod(NSString* root);
NS_ASSUME_NONNULL_END
