/* -*- Mode: C++; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 2 -*- */
/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef mozilla_dom_HTMLTemplateElement_h
#define mozilla_dom_HTMLTemplateElement_h

#include "mozilla/Attributes.h"
#include "nsIDOMHTMLElement.h"
#include "nsGenericHTMLElement.h"
#include "mozilla/dom/DocumentFragment.h"

namespace mozilla {
namespace dom {

class ShadowRoot;

class HTMLTemplateElement final : public nsGenericHTMLElement
{
public:
  explicit HTMLTemplateElement(already_AddRefed<mozilla::dom::NodeInfo>& aNodeInfo);

  // nsISupports
  NS_DECL_ISUPPORTS_INHERITED

  NS_DECL_CYCLE_COLLECTION_CLASS_INHERITED(HTMLTemplateElement,
                                           nsGenericHTMLElement)

  virtual nsresult Clone(mozilla::dom::NodeInfo *aNodeInfo, nsINode **aResult) const override;

  // A template with shadowrootmode never gets contents of its own: its
  // children are parsed straight into the shadow root attached to the parent,
  // so content() has to report nothing.
  DocumentFragment* Content()
  {
    return mDeclarativeShadowRoot ? nullptr : mContent.get();
  }

  bool IsDeclarativeShadowRoot() const
  {
    return !!mDeclarativeShadowRoot;
  }

  ShadowRoot* GetDeclarativeShadowRoot() const
  {
    return mDeclarativeShadowRoot;
  }

  void SetDeclarativeShadowRoot(ShadowRoot* aShadowRoot);

protected:
  virtual ~HTMLTemplateElement();

  virtual JSObject* WrapNode(JSContext *aCx, JS::Handle<JSObject*> aGivenProto) override;

  RefPtr<DocumentFragment> mContent;
  RefPtr<ShadowRoot> mDeclarativeShadowRoot;
};

} // namespace dom
} // namespace mozilla

#endif // mozilla_dom_HTMLTemplateElement_h

