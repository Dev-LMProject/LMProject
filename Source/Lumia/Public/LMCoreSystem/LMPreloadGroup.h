// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UObject/SoftObjectPtr.h"
#include "LMPreloadGroup.generated.h"

/**
 * 
 */
UCLASS()
class LUMIA_API ULMPreloadGroup : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category = "LM|Preload", meta = (AssetBundles = "Required"))
	TArray<TSoftObjectPtr<UObject>> RequiredAssets;
	
	// 해당 기능을 사용하기 전에 준비해야 하는 위젯, GA 등의 클래스다.
	UPROPERTY(EditAnywhere, Category = "LM|Preload", meta = (AssetBundles = "Required"))
	TArray<TSoftClassPtr<UObject>> RequiredClasses;

	// 늦게 도착해도 진행할 수 있는 장식 이펙트, 효과음 등이다.
	UPROPERTY(EditAnywhere, Category = "LM|Preload", meta = (AssetBundles = "Optional"))
	TArray<TSoftObjectPtr<UObject>> OptionalAssets;

	// 늦게 도착해도 진행할 수 있는 연출용 클래스다.
	UPROPERTY(EditAnywhere, Category = "LM|Preload", meta = (AssetBundles = "Optional"))
	TArray<TSoftClassPtr<UObject>> OptionalClasses;
};
