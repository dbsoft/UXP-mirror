/* -*- Mode: C++; tab-width: 2; indent-tabs-mode: nil; c-basic-offset: 2 -*- */
/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/ShadowStyleManager.h"

#include "mozilla/dom/Element.h"
#include "mozilla/dom/HTMLSlotElement.h"
#include "mozilla/dom/ShadowRoot.h"
#include "nsCSSRuleProcessor.h"
#include "nsContentUtils.h"
#include "nsIContent.h"
#include "nsRuleProcessorData.h"
#include "nsStyleSet.h"
#include "FontFace.h"
#include "nsCSSRules.h"

namespace mozilla {

using dom::ShadowRoot;

void
ShadowStyleManager::AddShadowRoot(ShadowRoot* aShadowRoot)
{
  MOZ_ASSERT(aShadowRoot);
  mShadowRoots.PutEntry(aShadowRoot);
}

void
ShadowStyleManager::RemoveShadowRoot(ShadowRoot* aShadowRoot)
{
  MOZ_ASSERT(aShadowRoot);
  mShadowRoots.RemoveEntry(aShadowRoot);
}

static void
WalkRuleProcessors(nsIStyleRuleProcessor* aRuleProc,
                   nsIStyleRuleProcessor::EnumFunc aFunc,
                   ElementDependentRuleProcessorData* aData,
                   nsRuleWalker* aRuleWalker = nullptr,
                   OriginRuleState* aState = nullptr)
{
  if (aRuleWalker && aState) {
    aState->FileRules(aRuleProc, aFunc, aData, aRuleWalker, SheetType::Shadow,
                      false);
    return;
  }
  nsTArray<nsCOMPtr<nsIStyleRuleProcessor>>* children =
    aRuleProc->GetChildRuleProcessors();
  if (children) {
    for (uint32_t i = 0; i < children->Length(); ++i) {
      (*aFunc)((*children)[i], aData);
    }
    return;
  }
  (*aFunc)(aRuleProc, aData);
}

void
ShadowStyleManager::WalkRules(nsIStyleRuleProcessor::EnumFunc aFunc,
                              ElementDependentRuleProcessorData* aData,
                              bool* aCutOffInheritance,
                              nsRuleWalker* aRuleWalker,
                              OriginRuleState* aState)
{
  *aCutOffInheritance = false;

  NS_ASSERTION(aData->mElement, "How did that happen?");

  // 1. Walk the rules in the element's own shadow root for :host / :host().
  aData->mTreeMatchContext.mOnlyMatchHostPseudo = true;
  aData->mElementIsFeatureless = true;

  if (ShadowRoot* currentShadow = aData->mElement->GetShadowRoot()) {
    if (nsCSSRuleProcessor* ruleProc = currentShadow->EnsureRuleProcessor()) {
      aData->mTreeMatchContext.mScopedRoot = aData->mElement;
      WalkRuleProcessors(ruleProc, aFunc, aData, aRuleWalker, aState);
    }
  }

  aData->mElementIsFeatureless = false;
  aData->mTreeMatchContext.mOnlyMatchHostPseudo = false;

  // 2. Walk enclosing shadow roots for ::slotted() rules if assigned to a slot.
  if (aData->mElement->GetAssignedSlot()) {
    aData->mTreeMatchContext.mRestrictToSlottedPseudo = true;

    // Only the shadow trees that contain a slot this element is actually
    // assigned to may contribute ::slotted() rules.  Walking every shadow
    // host on the flattened ancestor chain also picks up hosts the element
    // is merely a grandchild of, and rules from those then win the cascade
    // against the rule from the tree that really owns the slot.
    AutoTArray<ShadowRoot*, 2> stack;
    for (HTMLSlotElement* slot = aData->mElement->GetAssignedSlot();
         slot;
         slot = slot->GetAssignedSlot()) {
      ShadowRoot* currentShadow = slot->GetContainingShadow();
      if (!currentShadow) {
        continue;
      }
      stack.AppendElement(currentShadow);
    }

    // The stack is ordered innermost first; walk it outermost first.  The
    // scope root has to be the host of the shadow root whose rules are
    // being walked, not an unrelated host from further up the flattened
    // chain, or every inner ::slotted() rule terminates against the wrong
    // tree and is rejected.
    while (!stack.IsEmpty()) {
      ShadowRoot* shadow = stack.ElementAt(stack.Length() - 1);
      stack.RemoveElementAt(stack.Length() - 1);

      if (nsCSSRuleProcessor* ruleProc = shadow->EnsureRuleProcessor()) {
        aData->mTreeMatchContext.mForAssignedSlot = true;
        aData->mTreeMatchContext.mScopedRoot = shadow->GetHost();
        WalkRuleProcessors(ruleProc, aFunc, aData, aRuleWalker, aState);
      }
    }

    aData->mTreeMatchContext.mForAssignedSlot = false;
    aData->mTreeMatchContext.mRestrictToSlottedPseudo = false;
  }

  // 3. Walk enclosing shadow roots above the containing one for ::part() rules.
  //    ::part() pierces the encapsulation boundary in the opposite direction to
  //    ::slotted(): the rule is authored in an outer tree and has to reach an
  //    element nested below it, so every shadow root between the element and the
  //    document is walked, restricted to selectors that can pierce.  The scope
  //    root is the walked shadow's own host, which is what the ::part() scope
  //    check in SelectorMatches compares the part's host against, so a rule only
  //    reaches parts one level below the tree it is authored in.
  ShadowRoot* containingShadow = aData->mElement->GetContainingShadow();
  if (containingShadow &&
      aData->mElement->HasAttr(kNameSpaceID_None, nsGkAtoms::part)) {
    aData->mTreeMatchContext.mOnlyMatchHostPseudo = true;
    dom::Element* partHost = containingShadow->GetHost();
    for (ShadowRoot* enclosingShadow =
           partHost ? partHost->GetContainingShadow() : nullptr;
         enclosingShadow;
         enclosingShadow = enclosingShadow->GetHost()
                             ? enclosingShadow->GetHost()->GetContainingShadow()
                             : nullptr) {
      if (nsCSSRuleProcessor* ruleProc =
            enclosingShadow->EnsureRuleProcessor()) {
        aData->mTreeMatchContext.mScopedRoot = enclosingShadow->GetHost();
        WalkRuleProcessors(ruleProc, aFunc, aData, aRuleWalker, aState);
      }
    }
    aData->mTreeMatchContext.mOnlyMatchHostPseudo = false;
  }

  // 4. Walk the containing shadow root for elements inside a shadow tree.
  // Shadow DOM cuts off outer document style rules (encapsulation boundary).
  if (containingShadow) {
    if (nsCSSRuleProcessor* ruleProc = containingShadow->EnsureRuleProcessor()) {
      aData->mTreeMatchContext.mScopedRoot = containingShadow->GetHost();
      WalkRuleProcessors(ruleProc, aFunc, aData, aRuleWalker, aState);
    }
    *aCutOffInheritance = true;
  }

  aData->mTreeMatchContext.mScopedRoot = nullptr;
}

void
ShadowStyleManager::WalkAllRules(nsIStyleRuleProcessor::EnumFunc aFunc,
                                 ElementDependentRuleProcessorData* aData)
{
  if (mShadowRoots.IsEmpty()) {
    return;
  }
  for (auto iter = mShadowRoots.Iter(); !iter.Done(); iter.Next()) {
    ShadowRoot* shadowRoot = iter.Get()->GetKey();
    if (nsCSSRuleProcessor* ruleProc = shadowRoot->EnsureRuleProcessor()) {
      WalkRuleProcessors(ruleProc, aFunc, aData);
    }
  }
}

void
ShadowStyleManager::WalkAllHostRules(nsIStyleRuleProcessor::EnumFunc aFunc,
                                     ElementDependentRuleProcessorData* aData)
{
  if (mShadowRoots.IsEmpty() ||
      (!aData->mElement->HasChildren() && !aData->mElement->GetShadowRoot() &&
       !aData->mElement->HasAttr(kNameSpaceID_None, nsGkAtoms::part))) {
    return;
  }
  bool oldOnlyMatchHostPseudo = aData->mTreeMatchContext.mOnlyMatchHostPseudo;
  nsIContent* oldScopedRoot = aData->mTreeMatchContext.mScopedRoot;
  aData->mTreeMatchContext.mOnlyMatchHostPseudo = true;

  for (auto iter = mShadowRoots.Iter(); !iter.Done(); iter.Next()) {
    ShadowRoot* shadowRoot = iter.Get()->GetKey();
    dom::Element* host = shadowRoot->GetHost();
    // The element has to be inside the host, not the other way round: for
    // ::part() the host is an ancestor of the element, and asking whether
    // the host is a descendant of the element drops every shadow that could
    // contribute a ::part() rule.
    if (!host ||
        !nsContentUtils::ContentIsShadowIncludingDescendantOf(
           aData->mElement, host)) {
      continue;
    }
    if (nsCSSRuleProcessor* ruleProc = shadowRoot->EnsureRuleProcessor()) {
      aData->mTreeMatchContext.mScopedRoot = host;
      WalkRuleProcessors(ruleProc, aFunc, aData);
    }
  }

  aData->mTreeMatchContext.mScopedRoot = oldScopedRoot;
  aData->mTreeMatchContext.mOnlyMatchHostPseudo = oldOnlyMatchHostPseudo;
}

nsresult
ShadowStyleManager::MediumFeaturesChanged(nsPresContext* aPresContext,
                                          bool* aRulesChanged)
{
  *aRulesChanged = false;
  for (auto iter = mShadowRoots.Iter(); !iter.Done(); iter.Next()) {
    ShadowRoot* shadowRoot = iter.Get()->GetKey();
    if (nsCSSRuleProcessor* ruleProc = shadowRoot->EnsureRuleProcessor()) {
      if (ruleProc->MediumFeaturesChanged(aPresContext)) {
        *aRulesChanged = true;
      }
    }
  }
  return NS_OK;
}

void
ShadowStyleManager::AppendAllSheets(nsTArray<StyleSheet*>& aArray)
{
  for (auto iter = mShadowRoots.Iter(); !iter.Done(); iter.Next()) {
    ShadowRoot* shadowRoot = iter.Get()->GetKey();
    shadowRoot->AppendAllSheets(aArray);
  }
}

bool
ShadowStyleManager::AppendFontFaceRules(
  nsPresContext* aPresContext,
  nsTArray<nsFontFaceRuleContainer>& aArray)
{
  for (auto iter = mShadowRoots.Iter(); !iter.Done(); iter.Next()) {
    ShadowRoot* shadowRoot = iter.Get()->GetKey();
    nsCSSRuleProcessor* ruleProc = shadowRoot->EnsureRuleProcessor();
    if (ruleProc && !ruleProc->AppendFontFaceRules(aPresContext, aArray)) {
      return false;
    }
  }
 for (uint32_t i = 0; i < aArray.Length(); ++i) {
   nsCSSFontFaceRule* rule = aArray[i].mRule;
   nsCSSValue familyVal, srcVal;
   rule->GetDesc(eCSSFontDesc_Family, familyVal);
   rule->GetDesc(eCSSFontDesc_Src, srcVal);
   nsString family;
   if (familyVal.GetUnit() == eCSSUnit_String ||
       familyVal.GetUnit() == eCSSUnit_Ident) {
     familyVal.GetStringValue(family);
   }
   const nsCSSValue* head = &srcVal;
   if (srcVal.GetUnit() == eCSSUnit_List && srcVal.GetListValue()) {
     head = &srcVal.GetListValue()->mValue;
   }
  }
  return true;
}

} // namespace mozilla
