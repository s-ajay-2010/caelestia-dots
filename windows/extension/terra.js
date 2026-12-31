// Terra keeps its sign-in in the page's storage, not in a cookie, so only a page of Terra can read it
const token = () => localStorage.getItem("terra_auth_token");
const keep = () => {
    if (token())
        chrome.storage.local.set({ terraToken: token() });
    else
        chrome.storage.local.remove("terraToken");
};

keep();
setTimeout(keep, 5000); // Signing in may still be under way
addEventListener("visibilitychange", keep);
