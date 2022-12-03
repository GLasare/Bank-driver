#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <assert.h>
#include <inttypes.h>
#include <pthread.h>
#include "teller.h"
#include "account.h"
#include "account.c"
#include "error.h"
#include "debug.h"
#include "bank.h"
#include "branch.h"
#include "stdbool.h"
/*
 * deposit money into an account
 */

int
Teller_DoDeposit(Bank *bank, AccountNumber accountNum, AccountAmount amount)
{
  assert(amount >= 0);

  DPRINTF('t', ("Teller_DoDeposit(account 0x%"PRIx64" amount %"PRId64")\n",
                accountNum, amount));

  Account *account = Account_LookupByNumber(bank, accountNum);

  if (account == NULL) {
    return ERROR_ACCOUNT_NOT_FOUND;
  }
  pthread_mutex_lock(&(account->accountSem));
  int branchID = AccountNum_GetBranchID(accountNum);
  pthread_mutex_lock(&(bank->branches[branchID].lock));

  pthread_mutex_lock(&(bank->banklock));
  Account_Adjust(bank,account, amount, 1);
  pthread_mutex_unlock(&(bank->banklock));
  
  pthread_mutex_unlock(&(bank->branches[branchID].lock));
  pthread_mutex_unlock(&(account->accountSem));
  return ERROR_SUCCESS;
}

/*
 * withdraw money from an account
 */
int
Teller_DoWithdraw(Bank *bank, AccountNumber accountNum, AccountAmount amount)
{
  assert(amount >= 0);

  DPRINTF('t', ("Teller_DoWithdraw(account 0x%"PRIx64" amount %"PRId64")\n",
                accountNum, amount));

  Account *account = Account_LookupByNumber(bank, accountNum);

  if (account == NULL) {
    return ERROR_ACCOUNT_NOT_FOUND;
  }

  int BranchID = AccountNum_GetBranchID(accountNum);
  pthread_mutex_lock(&(account->accountSem));
  pthread_mutex_lock(&(bank->branches[BranchID].lock));
  if (amount > Account_Balance(account)) {
      pthread_mutex_unlock(&(account->accountSem));
      pthread_mutex_unlock(&(bank->branches[BranchID].lock));
    return ERROR_INSUFFICIENT_FUNDS;
  }

  pthread_mutex_lock(&(bank->banklock));
  Account_Adjust(bank,account, -amount, 1);
  pthread_mutex_unlock(&(bank->banklock));

  pthread_mutex_unlock(&(account->accountSem));
  pthread_mutex_unlock(&(bank->branches[BranchID].lock));
  return ERROR_SUCCESS;
}

/*
 * do a tranfer from one account to another account
 */
int
Teller_DoTransfer(Bank *bank, AccountNumber srcAccountNum,
                  AccountNumber dstAccountNum,
                  AccountAmount amount)
{
  assert(amount >= 0);

  DPRINTF('t', ("Teller_DoTransfer(src 0x%"PRIx64", dst 0x%"PRIx64
                ", amount %"PRId64")\n",
                srcAccountNum, dstAccountNum, amount));

  Account *srcAccount = Account_LookupByNumber(bank, srcAccountNum);
  if (srcAccount == NULL) {
    return ERROR_ACCOUNT_NOT_FOUND;
  }

  Account *dstAccount = Account_LookupByNumber(bank, dstAccountNum);
  if (dstAccount == NULL) {
    return ERROR_ACCOUNT_NOT_FOUND;
  }

  if(srcAccount == dstAccount){
    return ERROR_SUCCESS;
  }
  
  /*
   * If we are doing a transfer within the branch, we tell the Account module to
   * not bother updating the branch balance since the net change for the
   * branch is 0.
   */
  int updateBranch = !Account_IsSameBranch(srcAccountNum, dstAccountNum);
  if(Account_IsSameBranch(srcAccountNum,dstAccountNum)){
     if(srcAccount->accountNumber < dstAccount->accountNumber) {
        pthread_mutex_lock(&(srcAccount->accountSem));
        pthread_mutex_lock(&(dstAccount->accountSem));
      } else {
        pthread_mutex_lock(&(dstAccount->accountSem));
        pthread_mutex_lock(&(srcAccount->accountSem)); 
      } 
  } else {
    int srcBranchID = AccountNum_GetBranchID(srcAccountNum);
    int dstBranchID = AccountNum_GetBranchID(dstAccountNum);
    if (srcBranchID < dstBranchID) {
      pthread_mutex_lock(&(srcAccount->accountSem));
      pthread_mutex_lock(&(dstAccount->accountSem));
      pthread_mutex_lock(&(bank->branches[srcBranchID].lock));
      pthread_mutex_lock(&(bank->branches[dstBranchID].lock));
    } else {
      pthread_mutex_lock(&(dstAccount->accountSem));
      pthread_mutex_lock(&(srcAccount->accountSem));
      pthread_mutex_lock(&(bank->branches[dstBranchID].lock));
      pthread_mutex_lock(&(bank->branches[srcBranchID].lock));  
    }

    if (amount > Account_Balance(srcAccount)) {
      pthread_mutex_unlock(&(srcAccount->accountSem));
      pthread_mutex_unlock(&(dstAccount->accountSem));
      pthread_mutex_unlock(&(bank->branches[srcBranchID].lock));
      pthread_mutex_unlock(&(bank->branches[dstBranchID].lock));
      return ERROR_INSUFFICIENT_FUNDS;
    }

    pthread_mutex_lock(&(bank->banklock));
    Account_Adjust(bank, srcAccount, -amount, updateBranch);
    Account_Adjust(bank, dstAccount, amount, updateBranch);

      pthread_mutex_unlock(&(bank->banklock));
      pthread_mutex_unlock(&(srcAccount->accountSem));
      pthread_mutex_unlock(&(dstAccount->accountSem));
      pthread_mutex_unlock(&(bank->branches[srcBranchID].lock));
      pthread_mutex_unlock(&(bank->branches[dstBranchID].lock));
    return ERROR_SUCCESS;
  }

  if (amount > Account_Balance(srcAccount)) {
    pthread_mutex_unlock(&(srcAccount->accountSem));
    pthread_mutex_unlock(&(dstAccount->accountSem));  
    return ERROR_INSUFFICIENT_FUNDS;
  }

  pthread_mutex_lock(&(bank->banklock));
  Account_Adjust(bank, srcAccount, -amount, updateBranch);
  Account_Adjust(bank, dstAccount, amount, updateBranch);
  pthread_mutex_unlock(&(bank->banklock));

  pthread_mutex_unlock(&(srcAccount->accountSem));
  pthread_mutex_unlock(&(dstAccount->accountSem));
  return ERROR_SUCCESS;
}
