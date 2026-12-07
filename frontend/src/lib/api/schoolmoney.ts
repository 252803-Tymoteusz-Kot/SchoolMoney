// SchoolMoney API client functions
import { apiRequest } from './client';
import type {
  User,
  Wallet,
  Child,
  ClassChild,
  SchoolClass,
  Collection,
  CollectionInvoice,
  CollectionAudit,
  ReportCollection,
  ReportChild,
  ReportClass,
  ChatMessage,
  ChatThread,
  ChatContact,
  AdminUser,
} from '../types';

export const api = {
  // Auth
  auth: {
    login: (credentials: { email: string; password: string }) =>
      apiRequest<User>('/api/v1/auth/login', {
        method: 'POST',
        body: JSON.stringify(credentials),
      }),
    register: (data: {
      email: string;
      password: string;
      name: string;
      surname: string;
      phone?: string;
      avatar_url?: string;
      external_iban?: string;
    }) =>
      apiRequest<User>('/api/v1/auth/register', {
        method: 'POST',
        body: JSON.stringify(data),
      }),
    logout: () =>
      apiRequest<{ success: boolean }>('/api/v1/auth/logout', {
        method: 'POST',
      }),
    me: () => apiRequest<User>('/api/v1/me'),
    updateMe: (data: Partial<User>) =>
      apiRequest<User>('/api/v1/me', {
        method: 'PUT',
        body: JSON.stringify(data),
      }),
  },

  // Wallet
  wallet: {
    get: () => apiRequest<Wallet>('/api/v1/wallet'),
    topup: (amount: number) =>
      apiRequest<{ success: boolean; amount: number; new_balance: number }>('/api/v1/wallet/topup', {
        method: 'POST',
        body: JSON.stringify({ amount }),
      }),
    externalTransfer: (amount: number, destination_iban?: string) =>
      apiRequest<{ success: boolean; transferred_amount: number; destination_iban: string; new_balance: number }>(
        '/api/v1/wallet/external-transfer',
        {
          method: 'POST',
          body: JSON.stringify({ amount, destination_iban }),
        }
      ),
  },

  // Children
  children: {
    list: () => apiRequest<Child[]>('/api/v1/children'),
    add: (data: { first_name: string; last_name: string; avatar_url?: string; birth_date: string }) =>
      apiRequest<Child>('/api/v1/children', {
        method: 'POST',
        body: JSON.stringify(data),
      }),
    get: (id: string) => apiRequest<Child>(`/api/v1/children/${id}`),
    update: (id: string, data: Partial<Child>) =>
      apiRequest<Child>(`/api/v1/children/${id}`, {
        method: 'PUT',
        body: JSON.stringify(data),
      }),
    delete: (id: string) =>
      apiRequest<{ success: boolean }>(`/api/v1/children/${id}`, {
        method: 'DELETE',
      }),
    joinClass: (childId: string, accessCode: string) =>
      apiRequest<{ success: boolean; class_id: string; class_name: string; status: string; message: string }>(
        `/api/v1/children/${childId}/join-class`,
        {
          method: 'POST',
          body: JSON.stringify({ access_code: accessCode }),
        }
      ),
  },

  // Classes
  classes: {
    list: () => apiRequest<SchoolClass[]>('/api/v1/classes'),
    /** Any parent may create a class; become_treasurer (default true) appoints the creator as treasurer. */
    create: (data: { name: string; become_treasurer?: boolean; school_name?: string; description?: string; access_code?: string }) =>
      apiRequest<SchoolClass>('/api/v1/classes', {
        method: 'POST',
        body: JSON.stringify(data),
      }),
    get: (id: string) => apiRequest<SchoolClass>(`/api/v1/classes/${id}`),
    update: (id: string, data: Partial<SchoolClass>) =>
      apiRequest<SchoolClass>(`/api/v1/classes/${id}`, {
        method: 'PUT',
        body: JSON.stringify(data),
      }),
    /** Class owner appoints the treasurer: themself or a parent of an approved child of the class. */
    setTreasurer: (classId: string, userId: string) =>
      apiRequest<SchoolClass>(`/api/v1/classes/${classId}/treasurer`, {
        method: 'POST',
        body: JSON.stringify({ user_id: userId }),
      }),
    getChildren: (classId: string) => apiRequest<ClassChild[]>(`/api/v1/classes/${classId}/children`),
    approveChild: (classId: string, childId: string) =>
      apiRequest<{ success: boolean }>(`/api/v1/classes/${classId}/children/${childId}/approve`, {
        method: 'POST',
      }),
    rejectChild: (classId: string, childId: string) =>
      apiRequest<{ success: boolean }>(`/api/v1/classes/${classId}/children/${childId}/reject`, {
        method: 'POST',
      }),
    unenrollChild: (classId: string, childId: string) =>
      apiRequest<{ success: boolean }>(`/api/v1/classes/${classId}/children/${childId}`, {
        method: 'DELETE',
      }),
  },

  // Collections (Zbiórki)
  collections: {
    list: (params?: { class_id?: string; status?: 'active' | 'closed' }) => {
      const q = new URLSearchParams();
      if (params?.class_id) q.set('class_id', params.class_id);
      if (params?.status) q.set('status', params.status);
      const queryStr = q.toString() ? `?${q.toString()}` : '';
      return apiRequest<Collection[]>(`/api/v1/collections${queryStr}`);
    },
    create: (data: {
      class_id: string;
      title: string;
      description?: string;
      logo_url?: string;
      amount_per_child: number;
      start_date: string;
      end_date: string;
    }) =>
      apiRequest<Collection>('/api/v1/collections', {
        method: 'POST',
        body: JSON.stringify(data),
      }),
    get: (id: string) => apiRequest<Collection>(`/api/v1/collections/${id}`),
    update: (id: string, data: Partial<Collection>) =>
      apiRequest<Collection>(`/api/v1/collections/${id}`, {
        method: 'PUT',
        body: JSON.stringify(data),
      }),
    pay: (collectionId: string, childId: string, amount: number) =>
      apiRequest<{
        success: boolean;
        payment_id: string;
        amount: number;
        payer_new_balance: number;
        collection_new_balance: number;
      }>(`/api/v1/collections/${collectionId}/pay`, {
        method: 'POST',
        body: JSON.stringify({ child_id: childId, amount }),
      }),
    refund: (collectionId: string, paymentId: string) =>
      apiRequest<{ success: boolean; partial: boolean; remaining_paid: number; refunded_amount: number; new_user_balance: number }>(
        `/api/v1/collections/${collectionId}/refund`,
        {
          method: 'POST',
          body: JSON.stringify({ payment_id: paymentId }),
        }
      ),
    payout: (collectionId: string, amount: number, description: string) =>
      apiRequest<{ success: boolean; payout_amount: number; collection_balance: number; treasurer_balance: number }>(
        `/api/v1/collections/${collectionId}/payout`,
        {
          method: 'POST',
          body: JSON.stringify({ amount, description }),
        }
      ),
    deposit: (collectionId: string, amount: number, description?: string) =>
      apiRequest<{ success: boolean; deposited_amount: number; collection_balance: number; treasurer_balance: number }>(
        `/api/v1/collections/${collectionId}/deposit`,
        {
          method: 'POST',
          body: JSON.stringify({ amount, description }),
        }
      ),
    close: (collectionId: string) =>
      apiRequest<{ success: boolean; is_closed: boolean; refunded_parents_count: number; total_refunded_amount: number }>(
        `/api/v1/collections/${collectionId}/close`,
        {
          method: 'POST',
        }
      ),
    getAudit: (collectionId: string) => apiRequest<CollectionAudit>(`/api/v1/collections/${collectionId}/audit`),
    getInvoices: (collectionId: string) =>
      apiRequest<CollectionInvoice[]>(`/api/v1/collections/${collectionId}/invoices`),
  },

  // Reports
  reports: {
    getCollection: (collectionId: string) =>
      apiRequest<ReportCollection>(`/api/v1/reports/collection/${collectionId}`),
    getChild: (childId: string) => apiRequest<ReportChild>(`/api/v1/reports/child/${childId}`),
    getClass: (classId: string) => apiRequest<ReportClass>(`/api/v1/reports/class/${classId}`),
  },

  // Chat
  chat: {
    getClassMessages: (classId: string) => apiRequest<ChatMessage[]>(`/api/v1/chat/classes/${classId}`),
    sendClassMessage: (classId: string, message: string) =>
      apiRequest<ChatMessage>(`/api/v1/chat/classes/${classId}`, {
        method: 'POST',
        body: JSON.stringify({ message }),
      }),
    getDirectThreads: () => apiRequest<ChatThread[]>('/api/v1/chat/direct'),
    getContacts: () => apiRequest<ChatContact[]>('/api/v1/chat/contacts'),
    getDirectMessages: (otherUserId: string) => apiRequest<ChatMessage[]>(`/api/v1/chat/direct/${otherUserId}`),
    sendDirectMessage: (recipientId: string, message: string) =>
      apiRequest<ChatMessage>(`/api/v1/chat/direct/${recipientId}`, {
        method: 'POST',
        body: JSON.stringify({ message }),
      }),
  },

  // Admin (account administration only)
  admin: {
    getUsers: () => apiRequest<AdminUser[]>('/api/v1/admin/users'),
    toggleBlockUser: (userId: string) =>
      apiRequest<{ id: string; is_blocked: boolean }>(`/api/v1/admin/users/${userId}/toggle-block`, {
        method: 'POST',
      }),
  },

  // Documentation
  documentation: {
    getSpecification: () => apiRequest<any>('/api/v1/specification'),
    getDatabaseSchema: () => apiRequest<any>('/api/v1/database'),
    getMarkdown: () => apiRequest<{ markdown: string }>('/api/v1/documentation'),
  },
};
